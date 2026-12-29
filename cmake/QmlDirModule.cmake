# Creates a QML module from all .qml/.js files directly inside a directory
# (non-recursive). Every file with `pragma Singleton` is registered as a
# singleton. Usage: add_qml_dir_module(<URI> <source-dir>)
function(add_qml_dir_module arg_URI arg_DIR)
    file(GLOB qml_files LIST_DIRECTORIES false "${arg_DIR}/*.qml")
    file(GLOB js_files LIST_DIRECTORIES false "${arg_DIR}/*.js")

    if(NOT qml_files AND NOT js_files)
        message(WARNING "add_qml_dir_module(${arg_URI}): no QML files in ${arg_DIR}; skipping")
        return()
    endif()

    set(singleton_files)
    foreach(file IN LISTS qml_files)
        file(READ "${file}" content)
        if(content MATCHES "pragma Singleton")
            list(APPEND singleton_files "${file}")
        endif()
    endforeach()
    list(REMOVE_ITEM qml_files ${singleton_files})

    set_source_files_properties(${singleton_files} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

    qt_add_qml_module(caelestia-shell
        URI ${arg_URI}
        VERSION 1.0
        QML_FILES ${qml_files}
        RESOURCES ${js_files}
    )
endfunction()
