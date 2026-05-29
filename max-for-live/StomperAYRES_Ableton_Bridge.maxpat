{
    "patcher": {
        "fileversion": 1,
        "appversion": {
            "major": 9,
            "minor": 1,
            "revision": 4,
            "architecture": "x64",
            "modernui": 1
        },
        "classnamespace": "box",
        "rect": [ 99.0, 100.0, 640.0, 300.0 ],
        "boxes": [
            {
                "box": {
                    "id": "comment-title",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 32.0, 24.0, 520.0, 20.0 ],
                    "text": "StomperAYRES Ableton Bridge - envia BPM/transport/track para o Display"
                }
            },
            {
                "box": {
                    "id": "toggle-enable",
                    "maxclass": "toggle",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [ "int" ],
                    "parameter_enable": 0,
                    "patching_rect": [ 32.0, 72.0, 28.0, 28.0 ]
                }
            },
            {
                "box": {
                    "id": "comment-auto",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 32.0, 104.0, 80.0, 20.0 ],
                    "text": "AUTO ON"
                }
            },
            {
                "box": {
                    "id": "auto-load",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 3,
                    "outlettype": [ "bang", "int", "int" ],
                    "patching_rect": [ 192.0, 58.0, 83.0, 22.0 ],
                    "text": "live.thisdevice"
                }
            },
            {
                "box": {
                    "id": "auto-defer",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [ "" ],
                    "patching_rect": [ 192.0, 84.0, 64.0, 22.0 ],
                    "text": "deferlow"
                }
            },
            {
                "box": {
                    "id": "auto-delay",
                    "maxclass": "newobj",
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [ "bang" ],
                    "patching_rect": [ 192.0, 110.0, 72.0, 22.0 ],
                    "text": "delay 250"
                }
            },
            {
                "box": {
                    "id": "auto-one",
                    "maxclass": "message",
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [ "" ],
                    "patching_rect": [ 192.0, 136.0, 32.0, 22.0 ],
                    "text": "1"
                }
            },
            {
                "box": {
                    "id": "metro",
                    "maxclass": "newobj",
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [ "bang" ],
                    "patching_rect": [ 76.0, 74.0, 80.0, 22.0 ],
                    "text": "qmetro 100"
                }
            },
            {
                "box": {
                    "id": "bridge-js",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [ "" ],
                    "patching_rect": [ 76.0, 118.0, 176.0, 22.0 ],
                    "saved_object_attributes": {
                        "filename": "stomperayres_bridge.js",
                        "parameter_enable": 0
                    },
                    "text": "js stomperayres_bridge.js"
                }
            },
            {
                "box": {
                    "id": "udp",
                    "maxclass": "newobj",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 76.0, 164.0, 176.0, 22.0 ],
                    "text": "udpsend 127.0.0.1 49152"
                }
            },
            {
                "box": {
                    "id": "test-display",
                    "maxclass": "message",
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [ "" ],
                    "patching_rect": [ 292.0, 118.0, 50.0, 22.0 ],
                    "text": "test"
                }
            },
            {
                "box": {
                    "id": "test-udp-direct",
                    "maxclass": "message",
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [ "" ],
                    "patching_rect": [ 292.0, 150.0, 435.0, 22.0 ],
                    "text": "ableton_state tempo=124 isPlaying=1 track=Teste%20Bridge scene=Cena%201"
                }
            },
            {
                "box": {
                    "id": "comment-test",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 350.0, 118.0, 120.0, 20.0 ],
                    "text": "TEST DISPLAY"
                }
            },
            {
                "box": {
                    "id": "comment-test-direct",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 650.0, 150.0, 140.0, 20.0 ],
                    "text": "TEST UDP DIRETO"
                }
            },
            {
                "box": {
                    "id": "comment-help",
                    "maxclass": "comment",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "patching_rect": [ 32.0, 218.0, 584.0, 20.0 ],
                    "text": "Abra este .maxpat dentro do Max Audio Effect. Ele liga sozinho; use TEST DISPLAY para confirmar a ponte."
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "destination": [ "auto-delay", 0 ],
                    "source": [ "auto-defer", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "auto-one", 0 ],
                    "source": [ "auto-delay", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "auto-defer", 0 ],
                    "source": [ "auto-load", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "toggle-enable", 0 ],
                    "source": [ "auto-one", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "udp", 0 ],
                    "source": [ "bridge-js", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "bridge-js", 0 ],
                    "source": [ "metro", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "bridge-js", 0 ],
                    "source": [ "test-display", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "udp", 0 ],
                    "source": [ "test-udp-direct", 0 ]
                }
            },
            {
                "patchline": {
                    "destination": [ "metro", 0 ],
                    "source": [ "toggle-enable", 0 ]
                }
            }
        ],
        "autosave": 0,
        "oscreceiveudpport": 0
    }
}