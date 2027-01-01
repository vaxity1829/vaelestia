import QtQuick

// What a desktop that has never had widgets starts with: a wall of them at each
// side, and a floor grid to lay more on. It is the text of a widgets.json, read
// as one. Grid corners are fractions of the screen and what lies on a grid
// scales with it.
QtObject {
    readonly property string layout: `
{
    "version": 1,
    "widgets": [
        {
            "uid": "wmya03kt92d4q",
            "type": "lyrics",
            "screen": "",
            "x": 0.7832,
            "y": 0.48247,
            "size": 0.7762,
            "span": null,
            "corners": [[0.14404, 0.13645], [0.08434, -0.12879], [0.08434, 0.08975], [0.14404, -0.11861]],
            "stick": {
                "guide": "gwmy9uda8u2n3m",
                "u": 0.49486,
                "v": 0.47944,
                "size": [659.34805, 680.4],
                "turn": 0,
                "before": [[0.14189, 0.13883], [0.06514, -0.1073], [0.06848, 0.1139], [0.14189, -0.11476]]
            },
            "locked": false,
            "off": false,
            "settings": {
                "align": "center",
                "background": "card",
                "bgOpacity": 1,
                "font": "Calibri",
                "fontSize": 37,
                "hideEmpty": false,
                "italic": false,
                "width": 730
            }
        },
        {
            "uid": "wmya06wuq9wur",
            "type": "visualiser",
            "screen": "",
            "x": 0.78477,
            "y": 0.33719,
            "size": 1,
            "span": null,
            "corners": [[0.14083, 0.50995], [0.08568, -0.73103], [0.08568, -0.51133], [0.14083, 0.25779]],
            "stick": {
                "guide": "gwmy9uda8u2n3m",
                "u": 0.5,
                "v": 0.23078,
                "size": [659.34805, 680.4],
                "turn": 0,
                "before": null
            },
            "locked": false,
            "off": false,
            "settings": {"bars": 50, "gap": 6, "height": 70, "width": 570}
        },
        {
            "uid": "wmya09ai9g846",
            "type": "weather",
            "screen": "",
            "x": 0.8754,
            "y": 0.68463,
            "size": 0.75517,
            "span": {"h": 202.60225, "w": 328.70054},
            "corners": [[-0.03409, -0.1234], [0.18087, 0.06954], [0.18087, 0.28909], [-0.03409, -0.16167]],
            "stick": {
                "guide": "gwmy9uda8u2n3m",
                "u": 0.75538,
                "v": 0.78072,
                "size": [659.34805, 680.4],
                "turn": 0,
                "before": null
            },
            "locked": false,
            "off": false,
            "settings": {"bgOpacity": 1}
        },
        {
            "uid": "wmya0agdsiu4o",
            "type": "system",
            "screen": "",
            "x": 0.7304,
            "y": 0.64269,
            "size": 1.29258,
            "span": null,
            "corners": [[0.1753, 0.01134], [-0.08626, 0.16346], [-0.08626, 0.1155], [0.1753, -0.23988]],
            "stick": {
                "guide": "gwmy9uda8u2n3m",
                "u": 0.30344,
                "v": 0.78072,
                "size": [659.34805, 680.4],
                "turn": 0,
                "before": null
            },
            "locked": false,
            "off": false,
            "settings": {"bgOpacity": 1}
        },
        {
            "uid": "wmya0cdz2dx8",
            "type": "calendar",
            "screen": "",
            "x": 0.12958,
            "y": 0.30049,
            "size": 0.70816,
            "span": null,
            "corners": [[-0.22458, -0.25301], [0.08841, 0.10662], [0.09398, 0.11603], [-0.22388, -0.01451]],
            "stick": {
                "guide": "gwmy9sx2kg1qp4",
                "u": 0.18049,
                "v": 0.21349,
                "size": [657.52638, 676.71839],
                "turn": 0,
                "before": null
            },
            "locked": false,
            "off": false,
            "settings": {"bgOpacity": 1}
        },
        {
            "uid": "wmya0dmls93xw",
            "type": "media",
            "screen": "",
            "x": 0.13044,
            "y": 0.56798,
            "size": 0.74874,
            "span": null,
            "corners": [
                [-0.22686, -0.09979],
                [0.08982, -0.02563],
                [0.09855, -0.00586],
                [-0.22571, 0.15293]
            ],
            "stick": {
                "guide": "gwmy9sx2kg1qp4",
                "u": 0.18125,
                "v": 0.59518,
                "size": [657.52638, 676.71839],
                "turn": 0,
                "before": null
            },
            "locked": false,
            "off": false,
            "settings": {"bgOpacity": 1, "hideIdle": false}
        }
    ],
    "guides": [
        {
            "uid": "gwmy9sx2kg1qp4",
            "screen": "",
            "name": "Left wall",
            "corners": [[0.03801, 0.10278], [0.36489, 0.27963], [0.36801, 0.73278], [0.03801, 0.90278]],
            "cols": 6,
            "rows": 8,
            "style": "lines",
            "colour": "primary",
            "strength": 0.7,
            "line": 1.5,
            "extend": false,
            "snap": true,
            "lay": true,
            "shown": true,
            "keep": false,
            "locked": false,
            "carry": true
        },
        {
            "uid": "gwmy9uda8u2n3m",
            "screen": "",
            "name": "Right wall",
            "corners": [[0.66429, 0.26444], [0.99429, 0.09444], [0.99429, 0.89444], [0.66429, 0.72444]],
            "cols": 6,
            "rows": 8,
            "style": "lines",
            "colour": "primary",
            "strength": 0.7,
            "line": 1.5,
            "extend": false,
            "snap": true,
            "lay": true,
            "shown": true,
            "keep": false,
            "locked": false,
            "carry": true
        },
        {
            "uid": "gwmya0gqkn27y",
            "screen": "",
            "name": "Floor",
            "corners": [[0.33896, 0.78426], [0.65896, 0.78426], [0.93896, 1], [0.05896, 1]],
            "cols": 10,
            "rows": 6,
            "style": "lines",
            "colour": "primary",
            "strength": 0.7,
            "line": 1.5,
            "extend": false,
            "snap": true,
            "lay": true,
            "shown": true,
            "keep": false,
            "locked": false,
            "carry": true
        }
    ]
}
`
}
