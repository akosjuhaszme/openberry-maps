import bb.cascades 1.3
import bb.system 1.2

// BerryMaps main screen, laid out after the BlackBerry 10 UI Guidelines
// (PROGETTO.md §20):
//  - content is king: the map fills the screen, the action bar floats over it
//    and a single tap hides/shows it (immersive view);
//  - gestures instead of buttons (pinch, double tap, long press; I/O keys);
//  - signature action = Search (key S); Location (key M); Info in the
//    application menu (swipe down);
//  - search results grow from the bottom, next to the text field (thumb);
//  - transient errors as 3 s toasts with a fix, activity only after 3 s;
//  - sizes in design units (1 du = 9 px on the Q5).
// Gestures go to the C++ MapController ("map"), search to PlacesClient
// ("places"). Cascades has no QtQuick `Connections`.
Page {
    id: page

    property bool pinching: false
    property real lastX: 0
    property real lastY: 0
    property real lastT: 0
    property real velX: 0
    property real velY: 0
    property bool searching: false
    // Shown once before first use (legalSheet) and always in About.
    property string legalText: qsTr("You drive, the app only helps. Road signs, traffic rules, the police and what you see on the road always come first. Set the route before you start, and don't handle the phone while driving.") + "\n\n" +
        qsTr("Maps, routes, positions, speed limits, speed cameras, arrival times and timetables can be wrong, out of date, incomplete or missing. A route may lead over closed, private or unsuitable roads.") + "\n\n" +
        qsTr("Check yourself whether you need a vignette or have to pay a toll, and whether speed camera warnings are allowed where you drive. Fines, tolls and other costs are yours.") + "\n\n" +
        qsTr("Don't rely on the app in an emergency or where a mistake could put anyone in danger. The online services it uses belong to others and can stop at any time.") + "\n\n" +
        qsTr("OpenBerry Maps is free, open source, alpha software, provided as is, without any warranty. You use it at your own risk. As far as the law allows, its developers and contributors are not liable for any damage, loss, injury, fine or cost arising from its use.")
    property bool placeShown: false
    // Ko-fi page (About > Support the project), also shown as a QR code.
    property string supportUrl: "https://ko-fi.com/akosjuhaszme"
    property string placeName: ""
    property string placeAddress: ""
    property real placeLat: 0
    property real placeLon: 0
    // What a search result / long press is for: a place, or the route's start.
    property string searchTarget: "place"
    property bool originIsMe: true
    property string originName: qsTr("My location")
    property real originLat: 0
    property real originLon: 0
    property bool originFallbackPending: false
    property bool originFallback: false
    // Choosing the start: "Qui" (back to the GPS) only makes sense with a fix.
    property bool originHereOk: true
    // Route panel shrunk to one line, to see the route on the map.
    property bool routeCollapsed: false
    // Space taken by the floating action bar at the bottom.
    property real chromeHeight: actionBarVisibility == ChromeVisibility.Overlay ? ui.du(14) : 0

    function openOriginSearch() {
        page.originFallbackPending = false;
        page.originFallback = false;
        page.searchTarget = "origin";
        page.originHereOk = map.hasFix();
        page.openSearch();
    }

    // The address of a long-pressed point is still being looked up: not needed any more.
    function dropPointLookup() {
        places.cancelReverseGeocode();
        if (page.placeAddress == qsTr("Looking up address…")) page.placeAddress = "";
    }

    function openSearch() {
        page.dropPointLookup();
        if (page.originName == qsTr("Looking up address…")) page.originName = page.originIsMe ? qsTr("My location") : qsTr("Selected place");
        var c = map.centerLatLon();
        places.setBias(c.lat, c.lon);
        page.searching = true;
        page.actionBarVisibility = ChromeVisibility.Hidden;
        searchField.text = "";
        page.showFavorites();
        searchField.requestFocus();
    }

    // Empty search field: Casa / Lavoro / favourites instead of suggestions.
    function showFavorites() {
        sugModel.clear();
        // Contacts and Calendar can only copy an address: offer it first.
        var copied = page.searchTarget == "origin" ? "" : invoker.copiedPlace();
        if (copied != "") sugModel.append({ copied: true, main: copied, secondary: qsTr("Copied address") });
        var favs = places.favorites;
        for (var i = 0; i < favs.length; ++i) {
            var f = favs[i];
            sugModel.append({ fav: true, favId: f.id, main: f.label,
                              secondary: f.detail != "" ? f.detail : (f.kind == "home" ? qsTr("Home") : qsTr("Work")) });
        }
    }

    function closeSearch() {
        page.searching = false;
        page.originFallbackPending = false;
        places.cancel();
        searchField.text = "";
        searchField.loseFocus();
        keyPan.focusMap();
        page.actionBarVisibility = ChromeVisibility.Overlay;
    }

    function showPlace(name, address, lat, lon) {
        page.placeName = name;
        page.placeAddress = address;
        page.placeLat = lat;
        page.placeLon = lon;
        page.placeShown = true;
    }

    function closePlace() {
        places.cancelReverseGeocode();
        page.placeShown = false;
        map.clearPin();
    }

    // Start of the route: the GPS position, or a place/point chosen by the user.
    function originPoint() {
        if (!page.originIsMe) return { lat: page.originLat, lon: page.originLon };
        if (!map.hasFix()) {
            if (!map.locating) map.locateMe();
            toast.body = qsTr("Waiting for your location. Try again when the blue dot appears, or choose another starting point.");
            toast.show();
            return null;
        }
        return map.myPosition();
    }

    function planRoute(mode) {
        modeControl.selectedIndex = mode == "WALK" ? 1 : (mode == "BICYCLE" ? 2 : (mode == "TRANSIT" ? 3 : 0));
        if (page.originIsMe && !map.hasFix()) {
            // No GPS (indoors, or planning a trip): ask where to start from;
            // choosing it plans the route (places.placeResolved).
            if (!map.locating) map.locateMe();
            toast.body = qsTr("No GPS location. Choose a starting point.");
            toast.show();
            page.openOriginSearch();
            page.originFallbackPending = true;
            return;
        }
        var o = page.originPoint();
        if (!o) return;
        routing.plan(o.lat, o.lon, page.placeLat, page.placeLon, mode);
    }

    function replanRoute() {
        var o = page.originPoint();
        if (o) routing.plan(o.lat, o.lon, page.placeLat, page.placeLon, modeControl.selectedValue);
    }

    function useMyPosition() {
        page.originFallbackPending = false;
        page.originFallback = false;
        page.originIsMe = true;
        page.originName = qsTr("My location");
        if (page.searching) page.closeSearch();
        page.replanRoute();
    }

    // Frame the whole route above the route panel (not while guiding).
    function fitRoute() {
        if (!routing.hasRoute || nav.active) return;
        map.fitRoute(routeBoxLayout.layoutFrame.height + page.chromeHeight);
    }

    function closeRoute() {
        page.routeCollapsed = false;
        page.originFallbackPending = false;
        page.originFallback = false;
        routing.clear();
        page.originIsMe = true;
        page.originName = qsTr("My location");
        page.closePlace();
    }

    function distanceText(lat, lon) {
        var d = map.distanceTo(lat, lon);
        if (d < 0) return "";
        if (d < 1000) return qsTr("%1 m away").arg(Math.round(d));
        return qsTr("%1 km away").arg((d / 1000).toFixed(d < 10000 ? 1 : 0));
    }

    actionBarVisibility: ChromeVisibility.Overlay

    Menu.definition: MenuDefinition {
        helpAction: HelpActionItem {
            title: qsTr("About")
            onTriggered: infoSheet.open()
        }
        // Guidelines: Help on the left, Settings on the right of the app menu.
        settingsAction: SettingsActionItem {
            title: qsTr("Settings")
            onTriggered: { offline.refresh(); settingsSheet.open(); }
        }
    }

    actions: [
        ActionItem {
            title: qsTr("Search")
            enabled: !nav.active
            imageSource: "asset:///ic_search.png"
            ActionBar.placement: ActionBarPlacement.Signature
            shortcuts: [ Shortcut { key: "s" } ]
            onTriggered: {
                page.searchTarget = "place";
                page.openSearch();
            }
        },
        ActionItem {
            title: map.following ? qsTr("Following") : qsTr("Location")
            imageSource: map.following ? "asset:///ic_location_follow.png" : "asset:///ic_location.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            shortcuts: [ Shortcut { key: "m" } ]
            onTriggered: map.locateMe()
        },
        ActionItem {
            title: qsTr("Save place")
            enabled: page.placeShown
            imageSource: "asset:///ic_star.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: saveDialog.show()
        },
        ActionItem {
            title: qsTr("Report map error")
            enabled: page.placeShown
            imageSource: "asset:///ic_report.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: notePrompt.show()
        },
        InvokeActionItem {
            title: qsTr("Share")
            enabled: page.placeShown
            ActionBar.placement: ActionBarPlacement.InOverflow
            query {
                mimeType: "text/plain"
                invokeActionId: "bb.action.SHARE"
            }
            onTriggered: {
                data = page.placeName + "\n" + page.placeAddress +
                    "\nhttps://www.openstreetmap.org/?mlat=" + page.placeLat.toFixed(6) +
                    "&mlon=" + page.placeLon.toFixed(6) + "#map=17/" +
                    page.placeLat.toFixed(6) + "/" + page.placeLon.toFixed(6);
            }
        }
    ]

    // Zoom keys suggested by the guidelines; pinch and double tap are the
    // on-screen alternatives.
    // Passport keyboard: the app can be driven without touching the screen
    // (car mount). Page shortcuts do not fire while a text field has focus.
    shortcuts: [
        Shortcut { key: "i"; onTriggered: map.zoomIn() },
        Shortcut { key: "o"; onTriggered: map.zoomOut() },
        // N: start guidance on the shown route; while guiding, follow my position again.
        Shortcut {
            key: "n"
            onTriggered: {
                if (nav.active) map.locateMe();
                else if (routing.hasRoute && !routing.busy && !page.searching) nav.start();
            }
        },
        // E: end guidance.
        Shortcut {
            key: "e"
            onTriggered: {
                if (!nav.active) return;
                var arrived = nav.arrived;
                nav.stop();
                if (arrived) page.closeRoute();
            }
        },
        Shortcut { key: "v"; onTriggered: if (voice.available) voice.enabled = !voice.enabled },
        Shortcut { key: "h"; onTriggered: map.headingUp = !map.headingUp },
        // Z: show the whole route.
        Shortcut {
            key: "z"
            onTriggered: if (routing.hasRoute && !nav.active && !page.searching) page.fitRoute()
        },
        // R: recalculate from here (guiding), or plan the shown route again.
        Shortcut {
            key: "r"
            onTriggered: {
                if (nav.active) nav.reroute();
                else if (routing.hasRoute && !page.searching) page.replanRoute();
            }
        },
        // Space: the list of directions.
        Shortcut {
            key: "Space"
            onTriggered: {
                if (stepsSheet.opened) stepsSheet.close();
                else if (routing.hasRoute && !page.searching) stepsSheet.open();
            }
        },
        // 1-5: pick a search result (after leaving the text field).
        Shortcut { key: "1"; onTriggered: page.pickSuggestion(0) },
        Shortcut { key: "2"; onTriggered: page.pickSuggestion(1) },
        Shortcut { key: "3"; onTriggered: page.pickSuggestion(2) },
        Shortcut { key: "4"; onTriggered: page.pickSuggestion(3) },
        Shortcut { key: "5"; onTriggered: page.pickSuggestion(4) }
    ]

    function pickSuggestion(i) {
        if (!page.searching || i >= sugModel.size()) return;
        var item = sugModel.data([i]);
        if (item.copied) invoker.openText(item.main);
        else if (item.fav) places.openFavorite(item.favId);
        else places.choose(i);
    }

    onCreationCompleted: {
        Application.themeSupport.setPrimaryColor(Color.create("#1a73e8"));
        saveDialog.appendItem(qsTr("Home"));
        saveDialog.appendItem(qsTr("Work"));
        saveDialog.appendItem(qsTr("Favorite"));
        map.attach(mapHost);
        map.legalNoticeNeeded.connect(function () { legalSheet.open(); });
        keyPan.attach(page, pageContent, mapHost);
        map.toast.connect(function (text) {
            toast.body = text;
            toast.show();
        });
        map.locationStatusChanged.connect(function () {
            // Only a real GPS fix: guidance needs it, a network guess is km off.
            if (!map.hasGpsFix() || !page.originFallback || page.originIsMe ||
                    !(routing.hasRoute || routing.busy) || nav.active || page.searching) return;
            page.originFallback = false;
            page.useMyPosition();
        });
        // A place sent by another app (shared address, geo: or Google Maps link).
        invoker.openPlace.connect(function (name, address, lat, lon) {
            if (page.searching) page.closeSearch();
            if (nav.active) return;   // never interrupt guidance
            map.showPin(lat, lon, true);
            page.showPlace(name, address, lat, lon);
        });
        invoker.message.connect(function (text) {
            toast.body = text;
            toast.show();
        });
        places.error.connect(function (text) {
            toast.body = text;
            toast.show();
        });
        places.favoritesChanged.connect(function () {
            if (page.searching && searchField.text.trim() == "") page.showFavorites();
        });
        places.suggestionsChanged.connect(function () {
            if (searchField.text.trim() == "") return;   // the favourites stay
            sugModel.clear();
            sugModel.append(places.suggestions);
        });
        routing.error.connect(function (text) {
            toast.body = text;
            toast.show();
        });
        // Guidance: no action bar (glanceable screen, no complex input).
        routing.routeChanged.connect(page.fitRoute);
        track.saved.connect(function (fileName) {
            toast.body = qsTr("Track saved: %1").arg(fileName);
            toast.show();
        });
        nav.activeChanged.connect(function () {
            page.actionBarVisibility = nav.active ? ChromeVisibility.Hidden : ChromeVisibility.Overlay;
            // Active Frame: next manoeuvre while guiding, the normal snapshot otherwise.
            if (nav.active) Application.setCover(navCover);
            else Application.resetCover();
            keyPan.focusMap();
        });
        places.placeResolved.connect(function (name, address, lat, lon) {
            var target = page.searchTarget;
            page.searchTarget = "place";
            if (target == "origin") {
                var fallback = page.originFallbackPending && !map.hasFix();
                if (page.searching) page.closeSearch();
                page.originFallback = fallback;
                page.originIsMe = false;
                page.originName = name == qsTr("Selected place") ? address : name;
                page.originLat = lat;
                page.originLon = lon;
                page.replanRoute();
                return;
            }
            if (page.searching) {
                page.closeSearch();
                map.showPin(lat, lon, true);
            }
            page.showPlace(name, address, lat, lon);
        });
        osmNotes.noteCreated.connect(function (url) {
            toast.body = qsTr("Thank you, note sent to OpenStreetMap");
            toast.show();
        });
        osmNotes.error.connect(function (text) {
            toast.body = text;
            toast.show();
        });
    }

    Container {
        id: pageContent
        layout: DockLayout {}
        background: Color.create("#f2efe9")

        Container {
            id: mapHost
            focusPolicy: FocusPolicy.Touch
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            layout: AbsoluteLayout {}
            clipContentToBounds: true

            attachedObjects: [
                LayoutUpdateHandler {
                    onLayoutFrameChanged: map.setViewport(layoutFrame.width, layoutFrame.height)
                }
            ]

            onTouch: {
                if (page.pinching) return;
                var now = Date.now();
                if (event.isDown()) {
                    page.lastX = event.windowX;
                    page.lastY = event.windowY;
                    page.lastT = now;
                    page.velX = 0;
                    page.velY = 0;
                    map.panStart();
                } else if (event.isMove()) {
                    var dx = event.windowX - page.lastX;
                    var dy = event.windowY - page.lastY;
                    var dt = Math.max(1, now - page.lastT);
                    // Smoothed velocity in px/ms for the fling.
                    page.velX = 0.6 * (dx / dt) + 0.4 * page.velX;
                    page.velY = 0.6 * (dy / dt) + 0.4 * page.velY;
                    page.lastX = event.windowX;
                    page.lastY = event.windowY;
                    page.lastT = now;
                    map.panBy(dx, dy);
                } else if (event.isUp()) {
                    // A pause before lifting the finger means no fling.
                    if (now - page.lastT > 80) {
                        page.velX = 0;
                        page.velY = 0;
                    }
                    map.panEnd(page.velX, page.velY);
                } else {
                    map.panEnd(0, 0);
                }
            }

            gestureHandlers: [
                PinchHandler {
                    onPinchStarted: {
                        page.pinching = true;
                        map.pinchStart(event.midPointX, event.midPointY);
                    }
                    onPinchUpdated: map.pinchUpdate(event.pinchRatio)
                    onPinchEnded: {
                        map.pinchEnd();
                        page.pinching = false;
                    }
                    onPinchCancelled: {
                        map.pinchEnd();
                        page.pinching = false;
                    }
                },
                DoubleTapHandler {
                    onDoubleTapped: map.zoomInAt(event.x, event.y)
                },
                // Long press: "what is here" (reverse geocoding).
                LongPressHandler {
                    onLongPressed: {
                        if (page.searching || nav.active) return;
                        var p = map.screenToLatLon(event.x, event.y);
                        if (routing.hasRoute) {
                            // With a route open, a long press picks a new start.
                            page.searchTarget = "origin";
                            page.originName = qsTr("Looking up address…");
                            places.reverseGeocode(p.lat, p.lon);
                            return;
                        }
                        map.showPin(p.lat, p.lon, false);
                        page.showPlace(qsTr("Selected place"), qsTr("Looking up address…"), p.lat, p.lon);
                        places.reverseGeocode(p.lat, p.lon);
                    }
                },
                // Immersive view: a tap hides or shows the action bar.
                TapHandler {
                    onTapped: {
                        if (page.searching || nav.active) return;
                        page.actionBarVisibility =
                            page.actionBarVisibility == ChromeVisibility.Overlay
                                ? ChromeVisibility.Hidden : ChromeVisibility.Overlay;
                    }
                }
            ]
        }

        // Bottom-left, inline: GPS state and, after 3 s of waiting, activity.
        Container {
            horizontalAlignment: HorizontalAlignment.Left
            verticalAlignment: VerticalAlignment.Bottom
            visible: !page.searching && !page.placeShown
            leftPadding: ui.du(1)
            bottomPadding: page.chromeHeight + ui.du(4)
            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }

            ActivityIndicator {
                visible: map.loading
                running: map.loading
                preferredWidth: ui.du(5)
                preferredHeight: ui.du(5)
                verticalAlignment: VerticalAlignment.Center
            }
            Container {
                visible: map.locationStatus != ""
                verticalAlignment: VerticalAlignment.Center
                background: Color.create("#e6ffffff")
                leftPadding: ui.du(1)
                rightPadding: ui.du(1)
                Label {
                    text: map.locationStatus
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#1a73e8")
                }
            }
        }

        // Required attribution for the selected tile source.
        Container {
            horizontalAlignment: HorizontalAlignment.Right
            verticalAlignment: VerticalAlignment.Top
            topPadding: map.status != "" ? ui.du(12) : ui.du(1)
            Container {
                background: Color.create("#b3ffffff")
                leftPadding: ui.du(1)
                rightPadding: ui.du(1)
                Label {
                    text: map.attribution
                    textStyle.base: SystemDefaults.TextStyles.SubtitleText
                    textStyle.color: Color.create("#3c4043")
                }
                Label {
                    visible: routing.hasRoute && routing.mode != "TRANSIT"
                    text: qsTr("Routing © Valhalla / OpenStreetMap contributors")
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#3c4043")
                }
                Label {
                    visible: routing.hasRoute && routing.mode == "TRANSIT"
                    text: "<html>" + qsTr("Public transport data:") + " " +
                          "<a href=\"https://transitous.org/sources/\">" + qsTr("Transitous sources") + "</a></html>"
                    textFormat: TextFormat.Html
                    content.flags: TextContentFlag.ActiveText
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#3c4043")
                }
            }
        }

        // Place card (search result or long press), above the action bar.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            visible: page.placeShown && !page.searching && !routing.hasRoute
            bottomPadding: page.chromeHeight
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.White
                leftPadding: ui.du(2)
                rightPadding: ui.du(1)
                topPadding: ui.du(1.5)
                bottomPadding: ui.du(1.5)
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                Container {
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    Label {
                        text: page.placeName
                        textStyle.base: SystemDefaults.TextStyles.TitleText
                        textStyle.color: Color.create("#202124")
                    }
                    Label {
                        text: page.placeAddress
                        multiline: true
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.create("#5f6368")
                    }
                    Label {
                        text: page.distanceText(page.placeLat, page.placeLon) +
                              (map.distanceTo(page.placeLat, page.placeLon) >= 0 ? "  ·  " : "") + qsTr("OpenStreetMap")
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.create("#80868b")
                    }
                }
                Container {
                    verticalAlignment: VerticalAlignment.Top
                    Button {
                        text: "\u2715"
                        preferredWidth: ui.du(11)
                        horizontalAlignment: HorizontalAlignment.Right
                        onClicked: page.closePlace()
                    }
                    Button {
                        text: qsTr("Directions")
                        appearance: ControlAppearance.Primary
                        enabled: !routing.busy
                        preferredWidth: ui.du(22)
                        onClicked: page.planRoute("DRIVE")
                    }
                    // Trip planning: pick the start first, GPS or not.
                    Button {
                        text: qsTr("Starting point…")
                        enabled: !routing.busy
                        preferredWidth: ui.du(22)
                        onClicked: page.openOriginSearch()
                    }
                }
            }
        }

        // Route preview: mode, summary, steps, start (dark like the theme).
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            visible: (routing.hasRoute || routing.busy) && !nav.active && !page.searching
            bottomPadding: page.chromeHeight
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#202124")
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                topPadding: ui.du(1)
                bottomPadding: ui.du(1.5)
                attachedObjects: [
                    // The map frames the route in the space above this panel.
                    LayoutUpdateHandler {
                        id: routeBoxLayout
                        onLayoutFrameChanged: page.fitRoute()
                    }
                ]
                // Collapsed: summary only, the route stays visible on the map.
                Container {
                    visible: page.routeCollapsed
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    Label {
                        text: routing.busy ? qsTr("Calculating route…") : routing.summary
                        layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.base: SystemDefaults.TextStyles.TitleText
                        textStyle.color: Color.White
                    }
                    Button {
                        text: "\u25b4"
                        preferredWidth: ui.du(11)
                        onClicked: page.routeCollapsed = false
                    }
                    Button {
                        text: "\u2715"
                        preferredWidth: ui.du(11)
                        onClicked: page.closeRoute()
                    }
                }
                Container {
                    visible: !page.routeCollapsed
                    // Travel mode as four big tiles (icon + name). The hidden
                    // SegmentedControl below keeps the selected mode for the rest of the page.
                    Container {
                        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                        horizontalAlignment: HorizontalAlignment.Fill
                        bottomMargin: ui.du(1)
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.TopToBottom }
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            horizontalAlignment: HorizontalAlignment.Fill
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            background: modeControl.selectedIndex == 0 ? Color.White : Color.create("#d8dadd")
                            gestureHandlers: [ TapHandler { onTapped: modeControl.selectedIndex = 0 } ]
                            Label {
                                text: "🚗"
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.base: SystemDefaults.TextStyles.BigText
                            }
                            Label {
                                text: qsTr("Car")
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.color: modeControl.selectedIndex == 0 ? Color.create("#1a73e8") : Color.Black
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.TopToBottom }
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            leftMargin: ui.du(1)
                            horizontalAlignment: HorizontalAlignment.Fill
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            background: modeControl.selectedIndex == 1 ? Color.White : Color.create("#d8dadd")
                            gestureHandlers: [ TapHandler { onTapped: modeControl.selectedIndex = 1 } ]
                            Label {
                                text: "🚶"
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.base: SystemDefaults.TextStyles.BigText
                            }
                            Label {
                                text: qsTr("Walk")
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.color: modeControl.selectedIndex == 1 ? Color.create("#1a73e8") : Color.Black
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.TopToBottom }
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            leftMargin: ui.du(1)
                            horizontalAlignment: HorizontalAlignment.Fill
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            background: modeControl.selectedIndex == 2 ? Color.White : Color.create("#d8dadd")
                            gestureHandlers: [ TapHandler { onTapped: modeControl.selectedIndex = 2 } ]
                            Label {
                                text: "🚲"
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.base: SystemDefaults.TextStyles.BigText
                            }
                            Label {
                                text: qsTr("Bicycle")
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.color: modeControl.selectedIndex == 2 ? Color.create("#1a73e8") : Color.Black
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.TopToBottom }
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            leftMargin: ui.du(1)
                            horizontalAlignment: HorizontalAlignment.Fill
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            background: modeControl.selectedIndex == 3 ? Color.White : Color.create("#d8dadd")
                            gestureHandlers: [ TapHandler { onTapped: modeControl.selectedIndex = 3 } ]
                            Label {
                                text: "🚌"
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.base: SystemDefaults.TextStyles.BigText
                            }
                            Label {
                                text: qsTr("Transit")
                                horizontalAlignment: HorizontalAlignment.Center
                                textStyle.color: modeControl.selectedIndex == 3 ? Color.create("#1a73e8") : Color.Black
                            }
                        }
                    }
                    // Selected travel mode, shown only by the tiles above. Not a SegmentedControl:
                    // the hidden one still showed up as an extra Car/Walk row on the Passport.
                    Container {
                        id: modeControl
                        visible: false
                        property int selectedIndex: 0
                        property string selectedValue: ["DRIVE", "WALK", "BICYCLE", "TRANSIT"][selectedIndex]
                        onSelectedIndexChanged: {
                            var value = ["DRIVE", "WALK", "BICYCLE", "TRANSIT"][selectedIndex];
                            if (!routing.hasRoute || routing.mode == value) return;
                            var o = page.originPoint();
                            if (o) routing.changeMode(o.lat, o.lon, value);
                        }
                    }
                    SegmentedControl {
                        id: transitTimeControl
                        visible: modeControl.selectedValue == "TRANSIT"
                        Option { text: qsTr("Now"); value: "now" }
                        Option { text: qsTr("Depart at"); value: "depart" }
                        Option { text: qsTr("Arrive by"); value: "arrive" }
                        onSelectedValueChanged: {
                            if (selectedValue == "now") routing.setTime("now", new Date());
                        }
                    }
                    Container {
                        visible: modeControl.selectedValue == "TRANSIT" && transitTimeControl.selectedValue != "now"
                        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                        DateTimePicker {
                            id: transitTimePicker
                            title: qsTr("Date and time")
                            mode: DateTimePickerMode.DateTime
                            minuteInterval: 5
                            value: new Date()
                            layoutProperties: StackLayoutProperties { spaceQuota: 2 }
                        }
                        Button {
                            text: qsTr("Set time")
                            onClicked: routing.setTime(transitTimeControl.selectedValue, transitTimePicker.value)
                        }
                    }
                    // Start: GPS position, a searched place, or a long-pressed point.
                    Button {
                        horizontalAlignment: HorizontalAlignment.Fill
                        text: qsTr("From: %1").arg(page.originName)
                        onClicked: page.openOriginSearch()
                    }
                    Label {
                        text: qsTr("To: %1").arg(page.placeName)
                        textStyle.base: SystemDefaults.TextStyles.BodyText
                        textStyle.color: Color.create("#bdc1c6")
                    }
                    Container {
                        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                        Label {
                            text: routing.busy ? qsTr("Calculating route…") : routing.summary
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            verticalAlignment: VerticalAlignment.Center
                            textStyle.base: SystemDefaults.TextStyles.TitleText
                            textStyle.color: Color.White
                        }
                        Label {
                            id: bkkLabel
                            visible: text != ""
                            text: ""
                            multiline: true
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                            onCreationCompleted: {
                                routing.routeChanged.connect(function () {
                                    bkkLabel.text = "";
                                    if (routing.mode != "TRANSIT" || !routing.hasRoute) return;
                                    var leg = routing.firstTransitLeg();
                                    if (!leg.line || leg.lat < 47.35 || leg.lat > 47.62 || leg.lon < 18.92 || leg.lon > 19.34) return;
                                    bkk.departuresAt(leg.lat, leg.lon, leg.line);
                                });
                                bkk.departuresReady.connect(function (list) {
                                    if (list.length == 0) { bkkLabel.text = ""; return; }
                                    var parts = [];
                                    for (var i = 0; i < list.length; ++i)
                                        parts.push(list[i].minutes + " min" + (list[i].delayed ? "!" : ""));
                                    bkkLabel.text = qsTr("Live (BKK): ") + parts.join(", ") + "  ·  " + qsTr("Data: BKK");
                                });
                            }
                        }
                        ActivityIndicator {
                            running: routing.busy
                            visible: routing.busy
                            preferredWidth: ui.du(5)
                            preferredHeight: ui.du(5)
                            verticalAlignment: VerticalAlignment.Center
                        }
                    }
                    Container {
                        layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                        topPadding: ui.du(1)
                        Button {
                            text: qsTr("Start")
                            appearance: ControlAppearance.Primary
                            // Guidance follows the GPS: only from "La mia posizione".
                            enabled: routing.hasRoute && !routing.busy && page.originIsMe
                            layoutProperties: StackLayoutProperties { spaceQuota: 2 }
                            onClicked: nav.start()
                        }
                        Button {
                            text: qsTr("Steps")
                            enabled: routing.hasRoute
                            layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            onClicked: stepsSheet.open()
                        }
                        // Shrink to one line to see the route on the map.
                        Button {
                            text: "\u25be"
                            preferredWidth: ui.du(11)
                            onClicked: page.routeCollapsed = true
                        }
                        Button {
                            text: "\u2715"
                            preferredWidth: ui.du(11)
                            onClicked: page.closeRoute()
                        }
                    }
                }
            }
        }

        // Guidance: big glanceable banner on top (safety requirements);
        // slimmer when walking or cycling, where more map matters more.
        Container {
            id: navBanner
            property bool slim: routing.mode == "WALK" || routing.mode == "BICYCLE"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            visible: nav.active
            background: nav.degraded ? Color.create("#b06000") : Color.create("#0b57d0")
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            topPadding: navBanner.slim ? ui.du(0.8) : ui.du(1.5)
            bottomPadding: navBanner.slim ? ui.du(0.8) : ui.du(1.5)
            Container {
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                // Maneuver icon with the roundabout exit number on it; the
                // text glyph stays for transit and warning states.
                Container {
                    verticalAlignment: VerticalAlignment.Center
                    layout: DockLayout {}
                    ImageView {
                        visible: nav.maneuverIcon != ""
                        imageSource: nav.maneuverIcon
                        preferredWidth: navBanner.slim ? ui.du(9) : ui.du(15)
                        preferredHeight: navBanner.slim ? ui.du(9) : ui.du(15)
                        scalingMethod: ScalingMethod.AspectFit
                    }
                    Label {
                        visible: nav.maneuverIcon != "" && nav.roundaboutExit > 0
                        text: "" + nav.roundaboutExit
                        horizontalAlignment: HorizontalAlignment.Left
                        verticalAlignment: VerticalAlignment.Center
                        leftMargin: 0
                        translationX: navBanner.slim ? ui.du(3.1) : ui.du(5.4)
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: navBanner.slim ? 6 : 9
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.White
                    }
                    Label {
                        visible: nav.maneuverIcon == ""
                        text: nav.glyph
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: navBanner.slim ? 14 : 22
                        textStyle.color: Color.White
                    }
                }
                Container {
                    leftPadding: ui.du(2)
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    verticalAlignment: VerticalAlignment.Center
                    Label {
                        visible: nav.distanceText != ""
                        text: nav.distanceText
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: navBanner.slim ? 9 : 12
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.White
                    }
                    Label {
                        text: nav.instruction
                        multiline: !navBanner.slim
                        textStyle.base: navBanner.slim ? SystemDefaults.TextStyles.BodyText
                                                       : SystemDefaults.TextStyles.TitleText
                        textStyle.color: Color.White
                    }
                }
            }
            Container {
                visible: nav.lanes.length > 0
                topMargin: ui.du(0.5)
                horizontalAlignment: HorizontalAlignment.Center
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                ImageView {
                    visible: nav.lanes.length > 0
                    imageSource: nav.lanes.length > 0 ? nav.lanes[0].icon : ""
                    opacity: nav.lanes.length > 0 && nav.lanes[0].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 1
                    imageSource: nav.lanes.length > 1 ? nav.lanes[1].icon : ""
                    opacity: nav.lanes.length > 1 && nav.lanes[1].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 2
                    imageSource: nav.lanes.length > 2 ? nav.lanes[2].icon : ""
                    opacity: nav.lanes.length > 2 && nav.lanes[2].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 3
                    imageSource: nav.lanes.length > 3 ? nav.lanes[3].icon : ""
                    opacity: nav.lanes.length > 3 && nav.lanes[3].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 4
                    imageSource: nav.lanes.length > 4 ? nav.lanes[4].icon : ""
                    opacity: nav.lanes.length > 4 && nav.lanes[4].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 5
                    imageSource: nav.lanes.length > 5 ? nav.lanes[5].icon : ""
                    opacity: nav.lanes.length > 5 && nav.lanes[5].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 6
                    imageSource: nav.lanes.length > 6 ? nav.lanes[6].icon : ""
                    opacity: nav.lanes.length > 6 && nav.lanes[6].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
                ImageView {
                    visible: nav.lanes.length > 7
                    imageSource: nav.lanes.length > 7 ? nav.lanes[7].icon : ""
                    opacity: nav.lanes.length > 7 && nav.lanes[7].use ? 1.0 : 0.35
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    scalingMethod: ScalingMethod.AspectFit
                }
            }
            // "Then": the manoeuvre right after this one (within 150 m).
            Container {
                visible: nav.thenIcon != ""
                topMargin: ui.du(0.5)
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                Label {
                    text: qsTr("Then")
                    verticalAlignment: VerticalAlignment.Center
                    textStyle.base: SystemDefaults.TextStyles.BodyText
                    textStyle.color: Color.create("#d2e3fc")
                }
                ImageView {
                    imageSource: nav.thenIcon
                    verticalAlignment: VerticalAlignment.Center
                    leftMargin: ui.du(1)
                    preferredWidth: ui.du(6)
                    preferredHeight: ui.du(6)
                    scalingMethod: ScalingMethod.AspectFit
                }
            }
        }
        Container {
            id: navBottomBar
            property real barHeight: 0
            attachedObjects: [
                LayoutUpdateHandler { onLayoutFrameChanged: navBottomBar.barHeight = layoutFrame.height }
            ]
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            visible: nav.active
            background: Color.create("#202124")
            leftPadding: ui.du(2)
            rightPadding: ui.du(1)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
            Container {
                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                verticalAlignment: VerticalAlignment.Center
                // The street we are on (Valhalla street_names).
                Label {
                    visible: nav.street != ""
                    text: nav.street
                    textStyle.base: SystemDefaults.TextStyles.BodyText
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.color: Color.White
                }
                Label {
                    text: nav.remainingText
                    textStyle.base: nav.street != "" ? SystemDefaults.TextStyles.SmallText
                                                     : SystemDefaults.TextStyles.BodyText
                    textStyle.color: nav.street != "" ? Color.create("#d2e3fc") : Color.White
                }
            }
            // Map orientation while guiding: direction of travel up, or north up.
            Button {
                text: map.headingUp ? qsTr("North up") : qsTr("Heading up")
                preferredWidth: ui.du(22)
                onClicked: map.headingUp = !map.headingUp
            }
            // Voice prompts on/off (BerryAssistant server, see VoiceGuide).
            Button {
                visible: voice.available
                text: voice.enabled ? qsTr("Mute") : qsTr("Voice")
                preferredWidth: ui.du(18)
                onClicked: voice.enabled = !voice.enabled
            }
            Button {
                text: nav.arrived ? qsTr("Done") : qsTr("End")
                preferredWidth: ui.du(20)
                onClicked: {
                    nav.stop();
                    if (nav.arrived) page.closeRoute();
                }
            }
        }

        // Current speed + speed limit: a bubble on the map, bottom left, right
        // above the bottom bar (as in Google Maps and Waze), so it stays near
        // the car marker and out of the street name's way. The number turns red
        // when the chime would also warn (SpeedLimits::isOver). Three digits get a
        // smaller font: they must fit the bubble and the inside of the red ring.
        Container {
            horizontalAlignment: HorizontalAlignment.Left
            verticalAlignment: VerticalAlignment.Bottom
            visible: nav.active && (nav.speedKmh >= 0 || nav.speedLimit > 0)
            translationX: ui.du(1.5)
            translationY: -(navBottomBar.barHeight + ui.du(1.5))
            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
            Container {
                visible: nav.speedKmh >= 0
                preferredWidth: ui.du(15)
                preferredHeight: ui.du(15)
                layout: DockLayout {}
                ImageView {
                    imageSource: "asset:///speed_bubble.png"
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    scalingMethod: ScalingMethod.AspectFit
                }
                Container {
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    Label {
                        text: nav.speedKmh
                        horizontalAlignment: HorizontalAlignment.Center
                        bottomMargin: 0
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: nav.speedKmh >= 100 ? 11 : 13
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: nav.overSpeed ? Color.create("#d93025") : Color.create("#202124")
                    }
                    Label {
                        text: "km/h"
                        horizontalAlignment: HorizontalAlignment.Center
                        topMargin: 0
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.create("#5f6368")
                    }
                }
            }
            // Speed limit sign (OSM maxspeed): red ring, white inside, black number.
            Container {
                visible: nav.speedLimit > 0
                leftMargin: ui.du(1)
                preferredWidth: ui.du(15)
                preferredHeight: ui.du(15)
                layout: DockLayout {}
                ImageView {
                    imageSource: "asset:///speed_limit.png"
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    scalingMethod: ScalingMethod.AspectFit
                }
                Label {
                    text: nav.speedLimit
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    textStyle.fontSize: FontSize.PointValue
                    textStyle.fontSizeValue: nav.speedLimit >= 100 ? 9 : 12
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.color: Color.Black
                }
            }
        }

        // Speed camera ahead: how far, and its limit. Above the speed bubble while
        // guiding (and above the motorway question), else at the top left.
        Container {
            horizontalAlignment: HorizontalAlignment.Left
            verticalAlignment: nav.active ? VerticalAlignment.Bottom : VerticalAlignment.Top
            visible: cameraAlert.ahead && !page.searching
            translationX: ui.du(1.5)
            translationY: nav.active ? -(navBottomBar.barHeight + (nav.askMotorway ? ui.du(33) : ui.du(18)))
                                     : ui.du(12)
            background: Color.White
            leftPadding: ui.du(1)
            rightPadding: ui.du(1.5)
            topPadding: ui.du(0.5)
            bottomPadding: ui.du(0.5)
            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
            ImageView {
                imageSource: "asset:///speed_camera.png"
                preferredWidth: ui.du(9)
                preferredHeight: ui.du(9)
                verticalAlignment: VerticalAlignment.Center
                scalingMethod: ScalingMethod.AspectFit
            }
            Label {
                text: cameraAlert.distanceText
                verticalAlignment: VerticalAlignment.Center
                textStyle.fontSize: FontSize.PointValue
                textStyle.fontSizeValue: 11
                textStyle.fontWeight: FontWeight.Bold
                textStyle.color: Color.create("#202124")
            }
            Container {
                visible: cameraAlert.limit > 0
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: ui.du(10)
                preferredHeight: ui.du(10)
                layout: DockLayout {}
                ImageView {
                    imageSource: "asset:///speed_limit.png"
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    scalingMethod: ScalingMethod.AspectFit
                }
                Label {
                    text: cameraAlert.limit
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    textStyle.fontSize: FontSize.PointValue
                    textStyle.fontSizeValue: cameraAlert.limit >= 100 ? 6 : 8
                    textStyle.fontWeight: FontWeight.Bold
                    textStyle.color: Color.Black
                }
            }
        }

        // The driver keeps leaving a route with a motorway: one tap avoids motorways
        // on this trip. Goes away by itself (Navigator::askMotorway).
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            visible: nav.active && nav.askMotorway
            translationY: -(navBottomBar.barHeight + ui.du(17))
            leftPadding: ui.du(4)
            rightPadding: ui.du(4)
            Button {
                text: qsTr("Avoid motorways on this trip?")
                appearance: ControlAppearance.Primary
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: ui.du(14)
                onClicked: nav.avoidMotorways()
            }
        }

        // Search panel: suggestions grow upwards from the text field, so the
        // best match is the one nearest the thumb (guidelines).
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            visible: page.searching
            // Follows the active Cascades theme: StandardListItem titles are
            // white in the dark theme and near-black in the bright one, so the
            // panel must match or the titles become unreadable.
            background: Application.themeSupport.theme.colorTheme.style == VisualStyle.Dark
                        ? Color.create("#202124") : Color.create("#f8f9fa")

            ListView {
                id: suggestionList
                preferredHeight: ui.du(44)
                layout: StackListLayout { orientation: LayoutOrientation.BottomToTop }
                dataModel: ArrayDataModel { id: sugModel }
                function itemType(data, indexPath) {
                    return data.fav ? "fav" : "suggestion";
                }
                function removeFav(id) {
                    places.removeFavorite(id);
                }
                listItemComponents: [
                    ListItemComponent {
                        type: "suggestion"
                        StandardListItem {
                            title: ListItemData.main
                            description: ListItemData.secondary
                            status: ListItemData.contact ? qsTr("Contact") : ListItemData.event ? qsTr("Calendar") : ""
                        }
                    },
                    // Favourite: press and hold to remove it from the context menu.
                    ListItemComponent {
                        type: "fav"
                        StandardListItem {
                            id: favItem
                            title: ListItemData.main
                            description: ListItemData.secondary
                            contextActions: [
                                ActionSet {
                                    DeleteActionItem {
                                        title: qsTr("Delete")
                                        onTriggered: favItem.ListItem.view.removeFav(ListItemData.favId)
                                    }
                                }
                            ]
                        }
                    }
                ]
                onTriggered: {
                    var item = sugModel.data(indexPath);
                    if (item.copied) invoker.openText(item.main);
                    else if (item.fav) places.openFavorite(item.favId);
                    else places.choose(indexPath[0]);
                }
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Right
                rightPadding: ui.du(2)
                Label {
                    text: qsTr("Photon · OpenStreetMap")
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#9aa0a6")
                }
            }
            Container {
                layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                leftPadding: ui.du(1)
                rightPadding: ui.du(1)
                bottomPadding: ui.du(1)
                TextField {
                    id: searchField
                    hintText: page.searchTarget == "origin" ? qsTr("Search for a starting point") : qsTr("Search places or addresses")
                    layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                    verticalAlignment: VerticalAlignment.Center
                    input.submitKey: SubmitKey.Search
                    input.onSubmitted: {
                        // Enter = first (nearest) suggestion, or immediate search.
                        // The favourites of an empty field are not suggestions.
                        var first = places.firstPlaceIndex();
                        if (first >= 0) places.choose(first);
                        else places.searchNow(text);
                    }
                    onTextChanging: {
                        if (text.trim() == "") page.showFavorites();
                        places.autocomplete(text);
                    }
                }
                ActivityIndicator {
                    running: places.busy
                    visible: places.busy
                    preferredWidth: ui.du(5)
                    preferredHeight: ui.du(5)
                    verticalAlignment: VerticalAlignment.Center
                }
                Button {
                    text: page.searchTarget == "origin" && page.originHereOk ? qsTr("Here") : qsTr("Cancel")
                    preferredWidth: ui.du(18)
                    verticalAlignment: VerticalAlignment.Center
                    // Choosing the start: "Qui" = back to the GPS position.
                    onClicked: {
                        if (page.searchTarget == "origin" && page.originHereOk) {
                            page.searchTarget = "place";
                            page.useMyPosition();
                        } else {
                            page.searchTarget = "place";
                            page.closeSearch();
                        }
                    }
                }
            }
        }

        // Persistent tile source or network problems.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            visible: map.status != ""
            background: Color.create("#e6202124")
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            Label {
                text: map.status
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.White
            }
        }
    }

    attachedObjects: [
        SystemToast {
            id: toast
        },
        Sheet {
            id: settingsSheet
            property bool vignettesChanged: false
            onClosed: {
                keyPan.focusMap();
                if (vignettesChanged && routing.hasRoute && routing.mode == "DRIVE") page.replanRoute();
                vignettesChanged = false;
            }
            Page {
                titleBar: TitleBar {
                    title: qsTr("Settings")
                    dismissAction: ActionItem {
                        title: qsTr("Close")
                        onTriggered: settingsSheet.close()
                    }
                }
                actions: [
                    InvokeActionItem {
                        title: qsTr("Send debug log")
                        ActionBar.placement: ActionBarPlacement.OnBar
                        query {
                            mimeType: "text/plain"
                            invokeActionId: "bb.action.SHARE"
                            uri: "file:///accounts/1000/shared/misc/openberrymaps.log"
                        }
                    }
                ]
                ScrollView {
                    Container {
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(1)
                        bottomPadding: ui.du(2)
                        Header { title: qsTr("Map") }
                        RadioGroup {
                            Option {
                                text: qsTr("OpenStreetMap Standard")
                                value: "osm"
                                selected: map.tileSource == "osm"
                            }
                            Option {
                                text: qsTr("CARTO Voyager")
                                value: "carto-voyager"
                                selected: map.tileSource == "carto-voyager"
                            }
                            Option {
                                text: qsTr("CARTO Dark Matter")
                                value: "carto-dark-matter"
                                selected: map.tileSource == "carto-dark-matter"
                            }
                            Option {
                                text: qsTr("Downloaded map")
                                description: qsTr("Works without internet")
                                value: "offline"
                                enabled: offline.any || map.tileSource == "offline"
                                selected: map.tileSource == "offline"
                            }
                            Option {
                                text: qsTr("Custom URL template")
                                value: "custom"
                                selected: map.tileSource == "custom"
                            }
                            onSelectedValueChanged: map.tileSource = selectedValue
                        }
                        Container {
                            visible: map.tileSource == "custom"
                            topPadding: ui.du(1)
                            TextField {
                                id: customTileUrlField
                                hintText: qsTr("HTTPS URL with {z}, {x}, {y}")
                                text: map.customTileUrl
                            }
                            TextField {
                                id: customTileAttributionField
                                hintText: qsTr("Attribution required")
                                text: map.customTileAttribution
                            }
                            Button {
                                text: qsTr("Apply source")
                                onClicked: map.configureCustomTileSource(
                                               customTileUrlField.text,
                                               customTileAttributionField.text)
                            }
                        }
                        Header { title: qsTr("Map download") }
                        DropDown {
                            id: offlineCountry
                            title: qsTr("Country")
                            enabled: !offline.busy
                            visible: false
                            onSelectedValueChanged: if (selectedValue) offline.country = selectedValue
                            function fill() {
                                removeAll();
                                var list = offline.countries;
                                for (var i = 0; i < list.length; i++) {
                                    var o = countryOption.createObject();
                                    o.text = list[i].name;
                                    o.value = list[i].id;
                                    add(o);
                                    if (list[i].id == offline.country) o.selected = true;
                                }
                                visible = list.length > 0;
                            }
                            onCreationCompleted: offline.countriesChanged.connect(fill)
                            attachedObjects: [
                                ComponentDefinition {
                                    id: countryOption
                                    Option {}
                                }
                            ]
                        }
                        Label {
                            text: offline.status
                            multiline: true
                        }
                        ProgressIndicator {
                            visible: offline.busy
                            fromValue: 0
                            toValue: 100
                            value: offline.percent
                            horizontalAlignment: HorizontalAlignment.Fill
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            Button {
                                visible: offline.canDownload
                                text: offline.partial ? qsTr("Continue") : qsTr("Download %1").arg(offline.downloadSize)
                                onClicked: offline.download()
                            }
                            Button {
                                visible: offline.busy
                                text: qsTr("Stop")
                                onClicked: offline.cancel()
                            }
                            Button {
                                visible: offline.installed && !offline.busy
                                text: qsTr("Delete map")
                                onClicked: offline.remove()
                            }
                        }
                        Label {
                            text: qsTr("The map also steps in by itself where there is no signal. Search and new routes still need internet. Wi-Fi is recommended for the download.")
                            multiline: true
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                        }
                        RadioGroup {
                            Option {
                                text: qsTr("Automatic")
                                description: qsTr("Night between sunset and sunrise, based on your location")
                                value: "auto"
                                selected: map.styleMode == "auto"
                            }
                            Option {
                                text: qsTr("Day")
                                value: "day"
                                selected: map.styleMode == "day"
                            }
                            Option {
                                text: qsTr("Night")
                                value: "night"
                                selected: map.styleMode == "night"
                            }
                            onSelectedValueChanged: map.styleMode = selectedValue
                        }
                        Header { title: qsTr("Navigation") }
                        Label {
                            text: qsTr("Valhalla service address")
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            TextField {
                                id: valhallaBaseUrl
                                text: routing.baseUrl
                                hintText: "https://valhalla1.openstreetmap.de"
                                input.submitKey: SubmitKey.Done
                                input.onSubmitted: routing.baseUrl = text
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            }
                            Button {
                                text: qsTr("Save")
                                onClicked: routing.baseUrl = valhallaBaseUrl.text
                            }
                        }
                        Label {
                            text: qsTr("Transitous service address")
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            TextField {
                                id: transitBaseUrl
                                text: routing.transitBaseUrl
                                hintText: "https://api.transitous.org"
                                input.submitKey: SubmitKey.Done
                                input.onSubmitted: routing.transitBaseUrl = text
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            }
                            Button {
                                text: qsTr("Save")
                                onClicked: routing.transitBaseUrl = transitBaseUrl.text
                            }
                        }
                        Label {
                            text: "<html>" + qsTr("Public transport data:") + " " +
                                  "<a href=\"https://transitous.org/sources/\">" + qsTr("Transitous sources") + "</a></html>"
                            textFormat: TextFormat.Html
                            content.flags: TextContentFlag.ActiveText
                        }
                        Label {
                            text: qsTr("Own BKK API key (optional; the built-in key is used if empty)")
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            TextField {
                                id: bkkApiKeyField
                                text: routing.bkkApiKey
                                hintText: qsTr("Key from opendata.bkk.hu")
                                inputMode: TextFieldInputMode.Password
                                input.submitKey: SubmitKey.Done
                                input.onSubmitted: routing.bkkApiKey = text
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                            }
                            Button {
                                text: qsTr("Save")
                                onClicked: routing.bkkApiKey = bkkApiKeyField.text
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Voice guidance")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                enabled: voice.available
                                checked: voice.enabled
                                onCheckedChanged: voice.enabled = checked
                            }
                        }
                        Container {
                            visible: voice.engine == "clips" && voice.clipsAvailable
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Read street names")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: voice.streetNames
                                onCheckedChanged: voice.streetNames = checked
                            }
                        }
                        SegmentedControl {
                            Option {
                                text: qsTr("Offline voice")
                                value: "clips"
                                selected: voice.engine == "clips"
                            }
                            Option {
                                text: qsTr("TTS server")
                                value: "server"
                                selected: voice.engine == "server"
                            }
                            onSelectedValueChanged: voice.engine = selectedValue
                        }
                        Label {
                            visible: voice.engine == "clips"
                            multiline: true
                            text: voice.clipsAvailable ? qsTr("Built-in recorded prompts, no internet needed. The 5000 most frequent Hungarian street names are recorded too, a computer voice reads the others.")
                                                       : qsTr("This build has no recorded voice prompts.")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        Label {
                            visible: voice.engine == "server" && !voice.available
                            multiline: true
                            text: qsTr("Configure the TTS server URL and token to enable voice guidance.")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        Container {
                            visible: voice.engine == "server"
                            Label {
                                text: qsTr("TTS server base URL")
                            }
                            TextField {
                                id: voiceServerUrl
                                text: voice.serverUrl
                                hintText: "https://server.example"
                                input.submitKey: SubmitKey.Done
                            }
                            Label {
                                text: qsTr("TTS server token")
                            }
                            TextField {
                                id: voiceToken
                                text: voice.token
                                hintText: qsTr("Token")
                                inputMode: TextFieldInputMode.Password
                                input.submitKey: SubmitKey.Done
                            }
                            Button {
                                text: qsTr("Save voice settings")
                                onClicked: voice.configure(voiceServerUrl.text, voiceToken.text)
                            }
                        }
                        Button {
                            text: qsTr("Test voice")
                            enabled: voice.available
                            onClicked: voice.test()
                        }
                        Header { title: qsTr("Car routes") }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Avoid toll roads")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: routing.avoid("tolls")
                                onCheckedChanged: if (routing.setAvoid("tolls", checked) && routing.hasRoute && routing.mode == "DRIVE") page.replanRoute()
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Avoid motorways")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: routing.avoid("highways")
                                onCheckedChanged: if (routing.setAvoid("highways", checked) && routing.hasRoute && routing.mode == "DRIVE") page.replanRoute()
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Avoid ferries")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: routing.avoid("ferries")
                                onCheckedChanged: if (routing.setAvoid("ferries", checked) && routing.hasRoute && routing.mode == "DRIVE") page.replanRoute()
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Avoid unpaved roads")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: routing.avoid("unpaved")
                                onCheckedChanged: if (routing.setAvoid("unpaved", checked) && routing.hasRoute && routing.mode == "DRIVE") page.replanRoute()
                            }
                        }
                        Label {
                            multiline: true
                            text: qsTr("Hungarian motorways need an e-vignette: to skip them, turn on Avoid motorways.")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                multiline: true
                                text: qsTr("I only have county vignettes (Hungary)")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                id: vignetteToggle
                                checked: routing.vignettesOnly()
                                onCheckedChanged: {
                                    if (checked == routing.vignettesOnly()) return;
                                    routing.setVignettesOnly(checked);
                                    settingsSheet.vignettesChanged = true;
                                }
                            }
                        }
                        Container {
                            id: countyList
                            visible: vignetteToggle.checked
                            Label {
                                multiline: true
                                text: qsTr("Tick the counties you have a vignette for. Routes leave the motorway where it ends. Based on the 2027 decree: check the borders yourself.")
                                textStyle.base: SystemDefaults.TextStyles.SmallText
                            }
                            attachedObjects: [
                                ComponentDefinition {
                                    id: countyBox
                                    CheckBox {
                                        onCheckedChanged: {
                                            if (checked == routing.hasVignette(text)) return;
                                            routing.setVignette(text, checked);
                                            settingsSheet.vignettesChanged = true;
                                        }
                                    }
                                }
                            ]
                            onCreationCompleted: {
                                var counties = routing.vignetteCounties();
                                for (var i = 0; i < counties.length; ++i) {
                                    var box = countyBox.createObject();
                                    box.text = counties[i];
                                    box.checked = routing.hasVignette(counties[i]);
                                    countyList.add(box);
                                }
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Speed limit warning sound")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: nav.speedWarn
                                onCheckedChanged: nav.speedWarn = checked
                            }
                        }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Speed camera warning")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: cameraAlert.enabled
                                onCheckedChanged: cameraAlert.enabled = checked
                            }
                        }
                        Label {
                            multiline: true
                            text: qsTr("Fixed speed cameras in Hungary, from OpenStreetMap. The list may be incomplete.")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        Header { title: qsTr("Trips") }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Record trips as GPX")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: track.enabled
                                onCheckedChanged: track.enabled = checked
                            }
                        }
                        Label {
                            multiline: true
                            text: qsTr("While guiding, your route is saved to Documents/OpenBerryMaps as a GPX file.")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        Header { title: qsTr("Location") }
                        Container {
                            layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                            topPadding: ui.du(1)
                            Label {
                                text: qsTr("Contribute data to beaconDB")
                                layoutProperties: StackLayoutProperties { spaceQuota: 1 }
                                verticalAlignment: VerticalAlignment.Center
                            }
                            ToggleButton {
                                checked: map.contributeData
                                onCheckedChanged: map.contributeData = checked
                            }
                        }
                        Label {
                            multiline: true
                            text: qsTr("With a good GPS signal, OpenBerry Maps can send nearby Wi-Fi networks and cell towers with your location to beaconDB, a public database used to find your position. beaconDB stores measurements for lookup without sharing them with third parties, and publishes only aggregated data.") +
                                  (map.contributedCount > 0 ? " " + qsTr("Measurements sent so far: %1.").arg(map.contributedCount) : "")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                    }
                }
            }
        },
        // "Save place": Home / Work / Favorite.
        SystemListDialog {
            id: saveDialog
            title: qsTr("Save place")
            selectionMode: ListSelectionMode.Single
            confirmButton.label: qsTr("Save")
            // Items are appended in the Page's onCreationCompleted (bb.system
            // dialogs are plain QObjects without creationCompleted).
            onFinished: {
                if (result != SystemUiResult.ConfirmButtonSelection || selectedIndices.length == 0) return;
                var i = selectedIndices[0];
                if (i == 2) {
                    namePrompt.inputField.defaultText =
                        page.placeName == qsTr("Selected place") ? "" : page.placeName;
                    namePrompt.show();
                    return;
                }
                places.saveCurrent(i == 0 ? "home" : "work", "", page.placeLat, page.placeLon);
                toast.body = i == 0 ? qsTr("Saved as Home") : qsTr("Saved as Work");
                toast.show();
            }
        },
        // The favourite's label is the user's own.
        SystemPrompt {
            id: namePrompt
            title: qsTr("Favorite name")
            confirmButton.label: qsTr("Save")
            onFinished: {
                if (result != SystemUiResult.ConfirmButtonSelection) return;
                var name = inputFieldTextEntry().trim();
                places.saveCurrent("fav", name != "" ? name : qsTr("Favorite"), page.placeLat, page.placeLon);
            }
        },
        // Report map error to OSM.
        SystemPrompt {
            id: notePrompt
            title: qsTr("Report a map error")
            body: qsTr("Describe what is wrong here, e.g. one-way street, no entry, wrong name. The note is public on OpenStreetMap.")
            confirmButton.label: qsTr("Report")
            onFinished: {
                if (result != SystemUiResult.ConfirmButtonSelection) return;
                var text = inputFieldTextEntry().trim();
                if (text != "") osmNotes.createNote(page.placeLat, page.placeLon, text);
            }
        },
        // Active Frame during guidance (720x720 devices: 310x211, title footer
        // added by the system). Updated with the guidance, nothing else.
        SceneCover {
            id: navCover
            content: Container {
                background: nav.degraded ? Color.create("#b06000") : Color.create("#0b57d0")
                leftPadding: ui.du(1.5)
                rightPadding: ui.du(1.5)
                topPadding: ui.du(1)
                layout: StackLayout {}
                Container {
                    layout: StackLayout { orientation: LayoutOrientation.LeftToRight }
                    ImageView {
                        visible: nav.maneuverIcon != ""
                        imageSource: nav.maneuverIcon
                        verticalAlignment: VerticalAlignment.Center
                        preferredWidth: ui.du(8)
                        preferredHeight: ui.du(8)
                        scalingMethod: ScalingMethod.AspectFit
                    }
                    Label {
                        visible: nav.maneuverIcon == ""
                        text: nav.glyph
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: 14
                        textStyle.color: Color.White
                    }
                    Label {
                        text: nav.distanceText
                        leftMargin: ui.du(1)
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.fontSize: FontSize.PointValue
                        textStyle.fontSizeValue: 10
                        textStyle.fontWeight: FontWeight.Bold
                        textStyle.color: Color.White
                    }
                }
                Label {
                    text: nav.instruction
                    multiline: true
                    textStyle.base: SystemDefaults.TextStyles.BodyText
                    textStyle.color: Color.White
                }
                Label {
                    text: nav.remainingText
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#d2e3fc")
                }
            }
        },
        Sheet {
            id: stepsSheet
            onClosed: keyPan.focusMap()
            Page {
                titleBar: TitleBar {
                    title: qsTr("Directions")
                    dismissAction: ActionItem {
                        title: qsTr("Close")
                        onTriggered: stepsSheet.close()
                    }
                }
                Container {
                    Label {
                        text: routing.summary + "  \u00b7  " + qsTr("OpenStreetMap")
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        leftPadding: ui.du(2)
                    }
                    ListView {
                        dataModel: ArrayDataModel { id: stepsModel }
                        listItemComponents: [
                            ListItemComponent {
                                StandardListItem {
                                    title: ListItemData.instruction
                                    description: ListItemData.distance
                                }
                            }
                        ]
                    }
                }
                onCreationCompleted: {
                    routing.routeChanged.connect(function () {
                        stepsModel.clear();
                        stepsModel.append(routing.steps);
                    });
                }
            }
        },
        // First start: no way past it but the button. Comes back until it is accepted.
        Sheet {
            id: legalSheet
            peekEnabled: false
            onClosed: keyPan.focusMap()
            Page {
                titleBar: TitleBar { title: qsTr("Before you start") }
                ScrollView {
                    Container {
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        Label {
                            multiline: true
                            text: page.legalText
                        }
                        Button {
                            text: qsTr("I understand and accept")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: {
                                map.acceptLegalNotice();
                                legalSheet.close();
                            }
                        }
                    }
                }
            }
        },
        Sheet {
            id: feedbackSheet
            FeedbackPage {
                onClosed: feedbackSheet.close()
            }
        },
        Sheet {
            id: infoSheet
            onClosed: keyPan.focusMap()
            Page {
                titleBar: TitleBar {
                    title: qsTr("About")
                    dismissAction: ActionItem {
                        title: qsTr("Close")
                        onTriggered: infoSheet.close()
                    }
                }
                ScrollView {
                    Container {
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        Label {
                            text: "OpenBerry Maps " + map.version
                            textStyle.base: SystemDefaults.TextStyles.TitleText
                        }
                        Button {
                            text: qsTr("Send feedback")
                            onClicked: feedbackSheet.open()
                        }
                        Header { title: qsTr("Gestures") }
                        Label {
                            multiline: true
                            text: qsTr("Drag to move the map; flick to scroll.\nPinch or double-tap to zoom in.\nPress and hold to look up an address.\nDirections on a place card plans a route; Start begins guidance.\nDuring guidance, voice prompts can be muted, and the next manoeuvre also appears in the Active Frame.\nTap to show or hide the bottom bar.")
                        }
                        Header { title: qsTr("Keyboard") }
                        Label {
                            multiline: true
                            text: qsTr("S  search\nI  zoom in\nO  zoom out\nM  my location\nEnter (in search)  first result\n1-5 (search list, outside the text field)  pick a result\nN  start guidance; while guiding, follow my position\nE  end guidance\nR  recalculate the route\nV  voice on/off\nH  heading up / north up\nSpace  list of directions\nSlide a finger over the keys  move the map")
                        }
                        Header {
                            title: qsTr("Support the project")
                            visible: page.supportUrl != ""
                        }
                        Label {
                            visible: page.supportUrl != ""
                            multiline: true
                            text: qsTr("OpenBerry Maps is free and open source. If it is useful to you, you can support its development on Ko-fi:")
                        }
                        Label {
                            visible: page.supportUrl != ""
                            text: page.supportUrl
                            content.flags: TextContentFlag.ActiveText
                            textStyle.color: Color.create("#1a73e8")
                        }
                        Label {
                            visible: page.supportUrl != ""
                            multiline: true
                            text: qsTr("Or scan the code with another phone:")
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                        }
                        // Black on white even in the dark theme, so any phone camera reads it.
                        ImageView {
                            visible: page.supportUrl != ""
                            horizontalAlignment: HorizontalAlignment.Center
                            preferredWidth: ui.du(40)
                            preferredHeight: ui.du(40)
                            scalingMethod: ScalingMethod.AspectFit
                            imageSource: page.supportUrl != "" ? map.qrCodeUrl(page.supportUrl) : ""
                        }
                        Header { title: qsTr("Data") }
                        Label {
                            multiline: true
                            text: qsTr("Map: %1.\nSearch and address data: Photon and OpenStreetMap. Routes: Valhalla; public transport: Transitous.")
                                .arg(map.attribution)
                        }
                        Label {
                            text: "<html>" + qsTr("Public transport data:") + " " +
                                  "<a href=\"https://transitous.org/sources/\">" + qsTr("Transitous sources") + "</a></html>"
                            textFormat: TextFormat.Html
                            content.flags: TextContentFlag.ActiveText
                        }
                        Header { title: qsTr("Legal notice") }
                        Label {
                            multiline: true
                            text: page.legalText
                        }
                    }
                }
            }
        }
    ]
}
