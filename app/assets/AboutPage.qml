// SPDX-License-Identifier: GPL-3.0
import bb.cascades 1.3

// What the app is, how to use it, and what changed (Changelog.qml).
Page {
    id: aboutPage
    property string supportUrl: ""
    property string legalText: ""
    signal closed()
    signal feedback()
    titleBar: TitleBar {
        title: qsTr("About")
        dismissAction: ActionItem {
            title: qsTr("Close")
            onTriggered: aboutPage.closed()
        }
    }
    attachedObjects: [
        Invocation {
            id: kofiInvoke
            query: InvokeQuery {
                uri: "https://ko-fi.com/akosjuhaszme"
                invokeTargetId: "sys.browser"
            }
        },
        Invocation {
            id: repoInvoke
            query: InvokeQuery {
                uri: "https://github.com/akosjuhaszme/openberry-maps"
                invokeTargetId: "sys.browser"
            }
        }
    ]
    Container {
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            SegmentedControl {
                id: tabs
                horizontalAlignment: HorizontalAlignment.Fill
                Option {
                    text: qsTr("About")
                    selected: true
                }
                Option {
                    text: qsTr("Help")
                }
                Option {
                    text: qsTr("Changelog")
                }
                onSelectedIndexChanged: scroller.scrollToPoint(0, 0, ScrollAnimation.None)
            }
        }
        ScrollView {
            id: scroller
            horizontalAlignment: HorizontalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                bottomPadding: ui.du(3)

                // About
                Container {
                    visible: tabs.selectedIndex == 0
                    horizontalAlignment: HorizontalAlignment.Fill
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        ImageView {
                            imageSource: "asset:///app_icon.png"
                            horizontalAlignment: HorizontalAlignment.Center
                            scalingMethod: ScalingMethod.AspectFit
                            preferredWidth: ui.du(11)
                            preferredHeight: ui.du(11)
                        }
                        Label {
                            text: "OpenBerry Maps"
                            textStyle.base: SystemDefaults.TextStyles.BigText
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Label {
                            text: qsTr("Version %1").arg(_feedback.version)
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Label {
                            text: qsTr("Maps and navigation on open services")
                            multiline: true
                            horizontalAlignment: HorizontalAlignment.Center
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.textAlign: TextAlign.Center
                        }
                    }
                    InfoSection {
                        title: qsTr("About")
                        text: qsTr("Maps and turn-by-turn navigation for BlackBerry 10, without an account. A fork of BerryMaps by Damiano Lampisti.")
                    }
                    InfoSection {
                        title: qsTr("Data")
                        text: qsTr("Map: %1.\nSearch and address data: Photon and OpenStreetMap. Routes: Valhalla; public transport: Transitous.").arg(map.attribution)
                    }
                    Container {
                        leftPadding: ui.du(4)
                        rightPadding: ui.du(4)
                        bottomPadding: ui.du(2)
                        Label {
                            text: "<html>" + qsTr("Public transport data:") + " " +
                                  "<a href=\"https://transitous.org/sources/\">" + qsTr("Transitous sources") + "</a></html>"
                            textFormat: TextFormat.Html
                            content.flags: TextContentFlag.ActiveText
                        }
                    }
                    InfoSection {
                        title: qsTr("Legal notice")
                        text: aboutPage.legalText
                    }
                    InfoSection {
                        title: qsTr("Licence")
                        text: qsTr("Free software under the GNU GPL, version 3.")
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        Button {
                            text: qsTr("Bug report / feedback")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: aboutPage.feedback()
                        }
                        Button {
                            text: qsTr("Source code on GitHub")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: repoInvoke.trigger("bb.action.OPEN")
                        }
                    }
                    InfoSection {
                        title: qsTr("Support the project")
                        text: qsTr("If OpenBerry Maps is useful to you, you can support its development on Ko-fi. Scan the code with another phone or open the link.")
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        // White edge, so that other phones can read the code in the dark theme too.
                        Container {
                            horizontalAlignment: HorizontalAlignment.Center
                            background: Color.White
                            leftPadding: ui.du(1)
                            rightPadding: ui.du(1)
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            ImageView {
                                imageSource: aboutPage.supportUrl != "" ? map.qrCodeUrl(aboutPage.supportUrl) : ""
                                scalingMethod: ScalingMethod.AspectFit
                                preferredWidth: 370
                                preferredHeight: 370
                            }
                        }
                        Label {
                            text: "ko-fi.com/akosjuhaszme"
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Button {
                            text: qsTr("Open Ko-fi")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: kofiInvoke.trigger("bb.action.OPEN")
                        }
                    }
                }

                // Help
                Container {
                    visible: tabs.selectedIndex == 1
                    horizontalAlignment: HorizontalAlignment.Fill
                    InfoSection {
                        title: qsTr("Gestures")
                        text: qsTr("Drag to move the map; flick to scroll.\nPinch or double-tap to zoom in.\nPress and hold to look up an address.\nDirections on a place card plans a route; Start begins guidance.\nDuring guidance, voice prompts can be muted, and the next manoeuvre also appears in the Active Frame.\nTap to show or hide the bottom bar.")
                    }
                    InfoSection {
                        title: qsTr("Keyboard")
                        text: qsTr("S  search\nI  zoom in\nO  zoom out\nM  my location\nEnter (in search)  first result\n1-5 (search list, outside the text field)  pick a result\nN  start guidance; while guiding, follow my position\nE  end guidance\nR  recalculate the route\nV  voice on/off\nH  heading up / north up\nSpace  list of directions\nSlide a finger over the keys  move the map")
                    }
                    InfoSection {
                        title: qsTr("Maps without internet")
                        text: qsTr("Settings: download the map of a country. It steps in by itself where there is no signal. Search and routes still need a connection.")
                    }
                    InfoSection {
                        title: qsTr("Places from other apps")
                        text: qsTr("Share an address or a map link and choose OpenBerry Maps. From Contacts and Calendar, copy the address, then open the search here.")
                    }
                }

                // Changelog
                Changelog {
                    visible: tabs.selectedIndex == 2
                }
            }
        }
    }
}
