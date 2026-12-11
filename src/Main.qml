// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

import org.kde.bigscreen as Bigscreen
import org.kde.kirigami as Kirigami
import org.kde.bigscreen.updater 1.0

Controls.ApplicationWindow {
    id: root

    width: 1100
    height: 680
    minimumWidth: 620
    minimumHeight: 450
    visible: true
    title: qsTr("System Updates")

    readonly property real scaleFactor: Math.max(0.82, Math.min(width / 1280, height / 720))
    readonly property real unit: 8 * scaleFactor
    readonly property bool downloading: updater.state === Updater.Downloading
    readonly property bool restarting: updater.state === Updater.Restarting
    readonly property bool busy: updater.state === Updater.Checking || downloading || restarting
    property bool showingPackages: false
    property bool confirmedClose: false

    readonly property string statusTitle: {
        switch (updater.state) {
        case Updater.Checking: return qsTr("Checking for updates…")
        case Updater.UpToDate: return qsTr("Fedora is up to date")
        case Updater.UpdatesAvailable:
            return updater.updateCount === 1 ? qsTr("1 package update available")
                : qsTr("%1 package updates available").arg(updater.updateCount)
        case Updater.Downloading: return qsTr("Downloading updates…")
        case Updater.ReadyToRestart: return qsTr("Updates are ready to install")
        case Updater.Restarting: return qsTr("Restarting to install updates…")
        case Updater.Error: return qsTr("Couldn’t complete the update")
        default: return qsTr("Check for Fedora updates")
        }
    }

    readonly property string statusText: {
        switch (updater.state) {
        case Updater.UpdatesAvailable: return qsTr("Download the updates now and install them when you restart.")
        case Updater.ReadyToRestart: return qsTr("Fedora will install the downloaded updates while it restarts.")
        case Updater.Error: return updater.error
        default: return root.busy ? updater.operation : ""
        }
    }

    readonly property string statusIcon: {
        switch (updater.state) {
        case Updater.UpToDate: return "dialog-ok-apply"
        case Updater.Downloading: return "go-down"
        case Updater.ReadyToRestart:
        case Updater.Restarting: return "system-reboot-update"
        case Updater.Error: return "dialog-warning"
        default: return "system-software-update"
        }
    }

    function supportsBack(key) {
        return key === Qt.Key_Back || key === Qt.Key_Escape || key === Qt.Key_Backspace
            || key === Qt.Key_Cancel || key === Qt.Key_Close || key === Qt.Key_Exit;
    }

    function scaledFont(size, weight = Font.Normal) {
        return Qt.font({ family: Kirigami.Theme.defaultFont.family, pixelSize: root.unit * size, weight: weight });
    }

    function focusOverview() {
        Qt.callLater(() => {
            if (showingPackages || confirmation.visible)
                return;
            if (primaryButton.visible)
                primaryButton.forceActiveFocus();
            else if (exitButton.enabled)
                exitButton.forceActiveFocus();
            else
                screen.forceActiveFocus();
        });
    }

    function back() {
        if (showingPackages) {
            showingPackages = false;
            Qt.callLater(() => packagesButton.forceActiveFocus());
        } else {
            close();
        }
    }

    onClosing: (event) => {
        if (restarting) {
            event.accepted = false;
        } else if (downloading && !confirmedClose) {
            event.accepted = false;
            confirmation.openFor(false);
        }
    }

    Component.onCompleted: focusOverview()

    Connections {
        target: updater
        function onStateChanged() {
            if (updater.state !== Updater.UpdatesAvailable)
                root.showingPackages = false;
            root.focusOverview();
        }
    }

    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
    }

    Item {
        id: screen

        anchors.fill: parent
        focus: true

        Keys.onPressed: (event) => {
            if (root.supportsBack(event.key)) {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    root.back();
            }
        }

        ColumnLayout {
            id: overview

            anchors.centerIn: parent
            width: Math.min(parent.width - root.unit * 12, root.unit * 104)
            spacing: root.unit * 3
            visible: !root.showingPackages

            Kirigami.Heading {
                text: root.title
                font: root.scaledFont(5.5, Font.Light)
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: statusLayout.implicitHeight + root.unit * 7
                radius: Kirigami.Units.cornerRadius
                color: Kirigami.Theme.alternateBackgroundColor

                RowLayout {
                    id: statusLayout

                    anchors.fill: parent
                    anchors.margins: root.unit * 3.5
                    spacing: root.unit * 3

                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: root.unit * 8
                        Layout.preferredHeight: root.unit * 8
                        source: root.statusIcon
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: root.unit * 1.25

                        Kirigami.Heading {
                            Layout.fillWidth: true
                            level: 2
                            text: root.statusTitle
                            wrapMode: Text.Wrap
                            font: root.scaledFont(3.75)
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text.length > 0 && text !== root.statusTitle
                            text: root.statusText
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font: root.scaledFont(2.5)
                            maximumLineCount: 6
                            elide: Text.ElideRight
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: root.unit
                            spacing: root.unit * 2
                            visible: root.busy

                            Controls.ProgressBar {
                                Layout.fillWidth: true
                                from: 0
                                to: 100
                                value: Math.max(0, updater.progress)
                                indeterminate: updater.progress < 0
                                Accessible.name: root.statusTitle
                            }

                            Controls.Label {
                                visible: updater.progress >= 0
                                text: qsTr("%1%").arg(updater.progress)
                                font: root.scaledFont(2.4)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: root.unit * 1.5

                RemoteButton {
                    id: primaryButton

                    visible: !root.busy
                    text: {
                        switch (updater.state) {
                        case Updater.UpdatesAvailable: return qsTr("Download updates")
                        case Updater.ReadyToRestart: return qsTr("Restart and install")
                        case Updater.Error: return qsTr("Retry")
                        default: return qsTr("Check for updates")
                        }
                    }
                    icon.name: {
                        switch (updater.state) {
                        case Updater.UpdatesAvailable: return "go-down"
                        case Updater.ReadyToRestart: return "system-reboot-update"
                        default: return "view-refresh"
                        }
                    }
                    KeyNavigation.right: packagesButton.visible ? packagesButton : exitButton
                    KeyNavigation.down: KeyNavigation.right
                    onClicked: {
                        switch (updater.state) {
                        case Updater.UpdatesAvailable: updater.downloadUpdates(); break;
                        case Updater.ReadyToRestart: confirmation.openFor(true); break;
                        case Updater.Error: updater.retry(); break;
                        default: updater.checkForUpdates(); break;
                        }
                    }
                }

                RemoteButton {
                    id: packagesButton

                    visible: updater.state === Updater.UpdatesAvailable && updater.packages.length > 0
                    text: qsTr("Packages")
                    icon.name: "view-list-details"
                    flat: true
                    KeyNavigation.left: primaryButton
                    KeyNavigation.up: primaryButton
                    KeyNavigation.right: exitButton
                    KeyNavigation.down: exitButton
                    onClicked: {
                        root.showingPackages = true;
                        Qt.callLater(() => {
                            packageList.currentIndex = 0;
                            packageList.forceActiveFocus();
                        });
                    }
                }

                RemoteButton {
                    id: exitButton

                    enabled: !root.restarting
                    text: updater.state === Updater.ReadyToRestart ? qsTr("Later") : qsTr("Close")
                    icon.name: "window-close"
                    flat: true
                    KeyNavigation.left: packagesButton.visible ? packagesButton : primaryButton
                    KeyNavigation.up: KeyNavigation.left
                    onClicked: root.close()
                }

                Item { Layout.fillWidth: true }
            }
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: overview.width
            height: Math.min(parent.height - root.unit * 12, root.unit * 64)
            spacing: root.unit * 2
            visible: root.showingPackages

            Kirigami.Heading {
                text: qsTr("Packages to update")
                font: root.scaledFont(5.5, Font.Light)
            }

            ListView {
                id: packageList

                objectName: "packageList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: updater.packages
                boundsBehavior: Flickable.StopAtBounds
                Accessible.name: qsTr("Packages to update")
                Keys.onUpPressed: {
                    if (currentIndex > 0) {
                        decrementCurrentIndex();
                        Bigscreen.NavigationSoundEffects.playMovingSound();
                    }
                }
                Keys.onRightPressed: detailsBack.forceActiveFocus()
                Keys.onDownPressed: {
                    if (currentIndex < count - 1) {
                        incrementCurrentIndex();
                        Bigscreen.NavigationSoundEffects.playMovingSound();
                    } else {
                        detailsBack.forceActiveFocus();
                    }
                }
                Controls.ScrollBar.vertical: Controls.ScrollBar { policy: Controls.ScrollBar.AsNeeded }

                delegate: Controls.Label {
                    id: packageName

                    required property string modelData
                    width: packageList.width - root.unit
                    leftPadding: root.unit * 2
                    rightPadding: root.unit * 2
                    topPadding: root.unit * 1.25
                    bottomPadding: root.unit * 1.25
                    text: modelData
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font: root.scaledFont(2.5)

                    background: Bigscreen.DelegateBackground {
                        control: packageName
                        raisedBackground: false
                        translucentHighlight: true
                        highlighted: packageList.activeFocus && packageName.ListView.isCurrentItem
                    }
                }
            }

            RemoteButton {
                id: detailsBack

                text: qsTr("Back")
                icon.name: "go-previous"
                KeyNavigation.up: packageList
                KeyNavigation.left: packageList
                onClicked: root.back()
            }
        }
    }

    Controls.Dialog {
        id: confirmation

        property bool forRestart: false

        function openFor(restart) {
            if (visible)
                return;
            forRestart = restart;
            open();
        }

        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        modal: true
        padding: root.unit * 3.5
        width: Math.min(parent.width - root.unit * 10, root.unit * 76)
        title: forRestart ? qsTr("Restart now?") : qsTr("Close System Updates?")
        closePolicy: Controls.Popup.NoAutoClose
        onOpened: cancelButton.forceActiveFocus()
        onClosed: root.focusOverview()

        background: Bigscreen.PopupBackground {}
        header: null

        contentItem: ColumnLayout {
            spacing: root.unit * 2.5

            Kirigami.Heading {
                Layout.fillWidth: true
                text: confirmation.title
                wrapMode: Text.Wrap
                font: root.scaledFont(3.75, Font.Light)
            }

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: confirmation.forRestart
                    ? qsTr("Fedora will restart and install the updates before returning to Plasma.")
                    : qsTr("Reopen System Updates to check the download.")
                font: root.scaledFont(2.5)
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: root.unit * 1.5

                RemoteButton {
                    id: cancelButton

                    text: confirmation.forRestart ? qsTr("Cancel") : qsTr("Keep downloading")
                    KeyNavigation.right: confirmButton
                    KeyNavigation.down: confirmButton
                    backAction: () => confirmation.reject()
                    onClicked: confirmation.reject()
                }

                RemoteButton {
                    id: confirmButton

                    text: confirmation.forRestart ? qsTr("Restart and install") : qsTr("Close app")
                    icon.name: confirmation.forRestart ? "system-reboot-update" : "window-close"
                    KeyNavigation.left: cancelButton
                    KeyNavigation.up: cancelButton
                    backAction: () => confirmation.reject()
                    onClicked: {
                        confirmation.accept();
                        if (confirmation.forRestart) {
                            updater.restartAndInstall();
                        } else {
                            root.confirmedClose = true;
                            root.close();
                        }
                    }
                }
            }
        }
    }

    component RemoteButton: Controls.Button {
        id: button

        property var backAction: null
        property int armedKey: -1

        function isSelectKey(key) {
            return key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Select || key === Qt.Key_Space;
        }

        focusPolicy: Qt.StrongFocus
        autoRepeat: false
        padding: root.unit * 1.75
        leftPadding: root.unit * 2.25
        rightPadding: root.unit * 2.25
        opacity: enabled ? 1 : 0.5

        Kirigami.Theme.colorSet: Kirigami.Theme.Button
        Kirigami.Theme.inherit: false

        Keys.onPressed: (event) => {
            if (isSelectKey(event.key)) {
                event.accepted = true;
                if (!event.isAutoRepeat && armedKey === -1)
                    armedKey = event.key;
            } else if (backAction && root.supportsBack(event.key)) {
                event.accepted = true;
                if (!event.isAutoRepeat)
                    backAction();
            }
        }

        Keys.onReleased: (event) => {
            if (isSelectKey(event.key)) {
                event.accepted = true;
                if (!event.isAutoRepeat && armedKey === event.key) {
                    armedKey = -1;
                    clicked();
                }
            }
        }

        onActiveFocusChanged: {
            if (activeFocus) {
                Bigscreen.NavigationSoundEffects.playMovingSound();
                Bigscreen.NavigationRumble.playNavigationRumble();
            } else {
                armedKey = -1;
            }
        }

        onClicked: Bigscreen.NavigationSoundEffects.playClickedSound()

        contentItem: RowLayout {
            spacing: root.unit

            Kirigami.Icon {
                visible: button.icon.name.length > 0
                source: button.icon.name
                Layout.preferredWidth: root.unit * 3
                Layout.preferredHeight: root.unit * 3
            }

            Controls.Label {
                text: button.text
                font: root.scaledFont(2.65)
                Accessible.ignored: true
            }
        }

        background: Bigscreen.DelegateBackground {
            control: button
            raisedBackground: !button.flat
            translucentHighlight: button.flat
        }
    }
}
