// Windows port: upstream used libqalculate, which is unavailable on Windows.
// This is a compact recursive-descent expression evaluator with the same
// QML-facing API (Qalculator.eval / evalAsync / result / rawResult / busy).
#include "qalculator.hpp"

#include <qstringlist.h>
#include <qtconcurrentrun.h>

#include <cmath>

#include "util/i18n.hpp"

namespace caelestia::shell {

using Qt::StringLiterals::operator""_s;
using util::i18n::mark;

namespace {

struct Token {
    enum class Kind : quint8 { Number, Ident, Op, LParen, RParen, Comma };
    Kind kind;
    QString text;
    double number = 0;
};

QList<Token> tokenize(const QString& expr) {
    QList<Token> tokens;
    QString normalized = expr;
    normalized.remove(u' ');
    normalized.remove(u'\t');

    // Named locals instead of braced aggregates: MSVC can't convert a nested
    // braced-init-list through QList::append's parameter here.
    const auto push = [&tokens](Token::Kind kind, QString text = {}, double number = 0) {
        Token token;
        token.kind = kind;
        token.text = std::move(text);
        token.number = number;
        tokens.append(token);
    };

    for (int i = 0; i < normalized.size();) {
        const QChar c = normalized.at(i);

        if (c.isDigit() || c == u'.') {
            int end = i;
            while (end < normalized.size() && (normalized.at(end).isDigit() || normalized.at(end) == u'.'))
                ++end;
            bool valid = false;
            const double value = QStringView(normalized).mid(i, end - i).toDouble(&valid);
            if (!valid)
                return {};
            push(Token::Kind::Number, {}, value);
            i = end;
            continue;
        }

        if (c.isLetter() || c == u'π') {
            int end = i;
            while (end < normalized.size() && (normalized.at(end).isLetterOrNumber() || normalized.at(end) == u'_'))
                ++end;
            push(Token::Kind::Ident, normalized.mid(i, end - i));
            i = end;
            continue;
        }

        if (c == u'(') {
            push(Token::Kind::LParen);
            ++i;
            continue;
        }
        if (c == u')') {
            push(Token::Kind::RParen);
            ++i;
            continue;
        }
        if (c == u',') {
            push(Token::Kind::Comma);
            ++i;
            continue;
        }

        if (c == u'*' && i + 1 < normalized.size() && normalized.at(i + 1) == u'*') {
            push(Token::Kind::Op, u"^"_s);
            i += 2;
            continue;
        }

        if (c == u'+' || c == u'-' || c == u'*' || c == u'/' || c == u'%' || c == u'^') {
            push(Token::Kind::Op, QString(c));
            ++i;
            continue;
        }

        return {}; // Unsupported character
    }

    return tokens;
}

class Parser {
public:
    explicit Parser(const QList<Token>& tokens)
        : m_tokens(tokens) {}

    bool evaluate(double* out) {
        if (m_tokens.isEmpty())
            return false;
        const bool ok = parseExpr(out);
        return ok && m_pos >= m_tokens.size();
    }

private:
    const QList<Token>& m_tokens;
    int m_pos = 0;

    const Token* peek() const {
        return m_pos < m_tokens.size() ? &m_tokens.at(m_pos) : nullptr;
    }
    void advance() {
        ++m_pos;
    }

    // expr := term (('+' | '-') term)*
    bool parseExpr(double* out) {
        double value;
        if (!parseTerm(&value))
            return false;
        for (const Token* t = peek(); t && t->kind == Token::Kind::Op && (t->text == u"+" || t->text == u"-");
             t = peek()) {
            const QString op = t->text;
            advance();
            double rhs;
            if (!parseTerm(&rhs))
                return false;
            value = op == u"+" ? value + rhs : value - rhs;
        }
        *out = value;
        return true;
    }

    // term := unary (('*' | '/' | '%') unary)*
    bool parseTerm(double* out) {
        double value;
        if (!parseUnary(&value))
            return false;
        for (const Token* t = peek();
             t && t->kind == Token::Kind::Op && (t->text == u"*" || t->text == u"/" || t->text == u"%"); t = peek()) {
            const QString op = t->text;
            advance();
            double rhs;
            if (!parseUnary(&rhs))
                return false;
            if (op == u"*")
                value *= rhs;
            else if (op == u"/") {
                if (rhs == 0)
                    return false;
                value /= rhs;
            } else
                value = std::fmod(value, rhs);
        }
        *out = value;
        return true;
    }

    // unary := ('-' | '+') unary | power
    bool parseUnary(double* out) {
        const Token* t = peek();
        if (t && t->kind == Token::Kind::Op && t->text == u"-") {
            advance();
            double v;
            if (!parseUnary(&v))
                return false;
            *out = -v;
            return true;
        }
        if (t && t->kind == Token::Kind::Op && t->text == u"+") {
            advance();
            return parseUnary(out);
        }
        return parsePower(out);
    }

    // power := postfix ('^' unary)?  (right-associative)
    bool parsePower(double* out) {
        double base;
        if (!parsePostfix(&base))
            return false;
        const Token* t = peek();
        if (t && t->kind == Token::Kind::Op && t->text == u"^") {
            advance();
            double exponent;
            if (!parseUnary(&exponent))
                return false;
            *out = std::pow(base, exponent);
            return true;
        }
        *out = base;
        return true;
    }

    // postfix := primary   (factorial omitted: not representable in double cleanly)
    bool parsePostfix(double* out) {
        return parsePrimary(out);
    }

    bool parsePrimary(double* out) {
        const Token* t = peek();
        if (!t)
            return false;

        if (t->kind == Token::Kind::Number) {
            *out = t->number;
            advance();
            return true;
        }

        if (t->kind == Token::Kind::LParen) {
            advance();
            if (!parseExpr(out))
                return false;
            const Token* close = peek();
            if (!close || close->kind != Token::Kind::RParen)
                return false;
            advance();
            return true;
        }

        if (t->kind == Token::Kind::Ident) {
            const QString name = t->text;
            advance();

            if (name == u"pi" || name == u"π") {
                *out = M_PI;
                return true;
            }
            if (name == u"e") {
                *out = M_E;
                return true;
            }
            if (name == u"tau") {
                *out = 2 * M_PI;
                return true;
            }

            // Function call
            const Token* open = peek();
            if (!open || open->kind != Token::Kind::LParen)
                return false;
            advance();

            QList<double> args;
            const Token* next = peek();
            if (next && next->kind == Token::Kind::RParen) {
                advance(); // empty arg list
            } else {
                for (;;) {
                    double arg;
                    if (!parseExpr(&arg))
                        return false;
                    args.append(arg);
                    const Token* sep = peek();
                    if (sep && sep->kind == Token::Kind::Comma) {
                        advance();
                        continue;
                    }
                    break;
                }
                const Token* close = peek();
                if (!close || close->kind != Token::Kind::RParen)
                    return false;
                advance();
            }
            return applyFunction(name, args, out);
        }

        return false;
    }

    bool applyFunction(const QString& name, const QList<double>& args, double* out) {
        if (args.size() == 1) {
            const double x = args.first();
            if (name == u"sqrt")
                *out = std::sqrt(x);
            else if (name == u"cbrt")
                *out = std::cbrt(x);
            else if (name == u"sin")
                *out = std::sin(x);
            else if (name == u"cos")
                *out = std::cos(x);
            else if (name == u"tan")
                *out = std::tan(x);
            else if (name == u"asin")
                *out = std::asin(x);
            else if (name == u"acos")
                *out = std::acos(x);
            else if (name == u"atan")
                *out = std::atan(x);
            else if (name == u"ln")
                *out = std::log(x);
            else if (name == u"log")
                *out = std::log10(x);
            else if (name == u"log2")
                *out = std::log2(x);
            else if (name == u"exp")
                *out = std::exp(x);
            else if (name == u"abs")
                *out = std::fabs(x);
            else if (name == u"floor")
                *out = std::floor(x);
            else if (name == u"ceil")
                *out = std::ceil(x);
            else if (name == u"round")
                *out = std::round(x);
            else if (name == u"sign")
                *out = x < 0 ? -1.0 : (x > 0 ? 1.0 : 0.0);
            else
                return false;
            return true;
        }
        if (args.size() == 2) {
            const double a = args[0];
            const double b = args[1];
            if (name == u"atan2")
                *out = std::atan2(a, b);
            else if (name == u"pow")
                *out = std::pow(a, b);
            else if (name == u"mod")
                *out = std::fmod(a, b);
            else if (name == u"min")
                *out = std::min(a, b);
            else if (name == u"max")
                *out = std::max(a, b);
            else if (name == u"hypot")
                *out = std::hypot(a, b);
            else
                return false;
            return true;
        }
        return false;
    }
};

QString formatResult(double value) {
    if (std::isnan(value))
        return u"nan"_s;
    if (std::isinf(value))
        return value > 0 ? u"inf"_s : u"-inf"_s;
    return QString::number(value, 'g', 12);
}

QPair<QString, QString> evaluateExpr(const QString& expr) {
    const auto tokens = tokenize(expr);
    Parser parser(tokens);

    double result = 0;
    if (!parser.evaluate(&result))
        return { mark(u"error: invalid expression"_s), u"invalid expression"_s };

    const QString raw = formatResult(result);
    return { u"%1 = %2"_s.arg(expr, raw), raw };
}

} // namespace

QMutex Qalculator::s_calculatorMutex;

Qalculator::Qalculator(QObject* parent)
    : QObject(parent) {}

QString Qalculator::eval(const QString& expr, bool printExpr) {
    if (expr.isEmpty())
        return {};

    const auto [formatted, raw] = evaluate(expr);
    return printExpr ? formatted : raw;
}

void Qalculator::evalAsync(const QString& expr) {
    const auto gen = ++m_generation;

    if (expr.isEmpty()) {
        clearResult();
        setBusy(false);
        return;
    }

    setBusy(true);

    QtConcurrent::run([expr] {
        const QMutexLocker locker(&s_calculatorMutex);
        return evaluateExpr(expr);
    }).then(this, [this, gen](const QPair<QString, QString>& result) {
        applyResult(gen, result);
    });
}

QString Qalculator::result() const {
    return m_result;
}

QString Qalculator::rawResult() const {
    return m_rawResult;
}

bool Qalculator::busy() const {
    return m_busy;
}

QPair<QString, QString> Qalculator::evaluate(const QString& expr) {
    const QMutexLocker locker(&s_calculatorMutex);
    return evaluateExpr(expr);
}

void Qalculator::applyResult(quint64 gen, const QPair<QString, QString>& result) {
    if (gen != m_generation)
        return;

    const auto& [formatted, raw] = result;

    if (m_result != formatted) {
        m_result = formatted;
        emit resultChanged();
    }
    if (m_rawResult != raw) {
        m_rawResult = raw;
        emit rawResultChanged();
    }

    setBusy(false);
}

void Qalculator::clearResult() {
    if (!m_result.isEmpty()) {
        m_result.clear();
        emit resultChanged();
    }
    if (!m_rawResult.isEmpty()) {
        m_rawResult.clear();
        emit rawResultChanged();
    }
}

void Qalculator::setBusy(bool busy) {
    if (m_busy == busy)
        return;

    m_busy = busy;
    emit busyChanged();
}

} // namespace caelestia::shell
