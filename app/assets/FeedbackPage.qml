// SPDX-License-Identifier: MIT
import bb.cascades 1.3

// Opens the phone's own mail composer with a prepared message.
// The log goes in only when the box is ticked.
Page {
    id: feedbackPage
    signal closed()
    titleBar: TitleBar {
        title: qsTr("Send feedback")
        dismissAction: ActionItem {
            title: qsTr("Close")
            onTriggered: feedbackPage.closed()
        }
    }
    ScrollView {
        Container {
            leftPadding: ui.du(3)
            rightPadding: ui.du(3)
            topPadding: ui.du(3)
            bottomPadding: ui.du(3)
            Label {
                text: qsTr("Found a fault, or have an idea? Write an e-mail. English or Hungarian is fine. You see the whole message before you send it.")
                multiline: true
            }
            Label {
                text: qsTr("Already filled in: %1").arg(_feedback.system)
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
            }
            CheckBox {
                id: logBox
                text: qsTr("Add the app's log")
                checked: false
            }
            Label {
                text: qsTr("The log shows what the app did. It helps when something went wrong. Links, names in quotes and the places of map tiles in it are hidden.")
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
            }
            Button {
                text: qsTr("Write e-mail")
                horizontalAlignment: HorizontalAlignment.Center
                onClicked: _feedback.write(logBox.checked ? map.recentLog() : "")
            }
            Label {
                text: _feedback.error
                visible: _feedback.error != ""
                multiline: true
            }
            Label {
                text: _feedback.address
                visible: _feedback.address != ""
                horizontalAlignment: HorizontalAlignment.Center
            }
            Divider {
            }
            Label {
                text: qsTr("No e-mail on this phone? Scan this code with another device to open the form on GitHub. It needs a GitHub account, and what you write there is public.")
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.textAlign: TextAlign.Center
            }
            ImageView {
                imageSource: map.qrCodeUrl(_feedback.formUrl)
                horizontalAlignment: HorizontalAlignment.Center
                scalingMethod: ScalingMethod.AspectFit
                preferredWidth: 370
                preferredHeight: 370
            }
            Label {
                text: _feedback.formUrl.replace("https://", "")
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.textAlign: TextAlign.Center
            }
        }
    }
}
