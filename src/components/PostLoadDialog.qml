import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    objectName: "postDialog"
    modal: true
    closePolicy: Popup.NoAutoClose
    width: 780
    height: dialog.success ? 300 : Math.min(860, parent ? parent.height - 24 : 840)
    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0

    property bool success: false
    property bool copied: false
    property bool tokenReady: api.challengeState !== "" && api.hasFreshToken("post_load")
    property string errorTrigger: api.lastError + "|" + api.lastErrorCode + "|" + api.errorDetails.length
    property var equipmentOptions: ["Box Truck", "Hotshot", "Power Only", "Cargo Van", "Sprinter Van",
                                   "Straight Truck", "Dry Van", "Flatbed", "Reefer", "Step Deck"]

    function fieldError(field) {
        var trigger = dialog.errorTrigger
        return trigger !== "" ? api.errorFor(field) : ""
    }
    function resetForm() {
        originField.text = ""
        destField.text = ""
        equipBox.currentIndex = 0
        lengthField.text = ""
        rateField.text = ""
        weightField.text = ""
        milesField.text = ""
        pickupField.text = ""
        commodityField.text = ""
        companyField.text = ""
        phoneField.text = ""
        emailField.text = ""
        sourceField.text = ""
        notesField.text = ""
        dialog.success = false
        dialog.copied = false
        api.clearErrors()
        api.cancelChallenge()
    }
    function openFresh() {
        resetForm()
        open()
        if (!api.configLoaded) api.loadConfig()
    }
    function submit() {
        api.postLoad({
            origin: originField.text,
            dest: destField.text,
            equipment: equipBox.currentText,
            truck_length: lengthField.text,
            rate: rateField.text,
            weight: weightField.text,
            miles: milesField.text,
            pickup_window: pickupField.text,
            commodity: commodityField.text,
            company: companyField.text,
            broker_phone: phoneField.text,
            broker_email: emailField.text,
            source_ref: sourceField.text,
            notes: notesField.text
        })
    }
    function challengeLabel() {
        if (api.challengeState === "waiting") return "Complete the human check in your browser, then return here."
        if (api.challengeState === "ready") return "Human check complete."
        if (api.challengeState === "failed") return api.lastError !== "" ? api.lastError : "Human check failed. Try again."
        return ""
    }

    Connections {
        target: api
        function onPostSucceeded(id, manageUrl) {
            dialog.success = true
            dialog.copied = false
            backend.refresh()
        }
    }

    background: Rectangle {
        color: theme.surface
        border.color: theme.border
        border.width: 1
        radius: 10
    }

    contentItem: ColumnLayout {
        spacing: 8
        anchors.margins: 18

        Text {
            Layout.fillWidth: true
            visible: !dialog.success
            text: "Post a load — free"
            color: theme.foreground
            font.pixelSize: 22
            font.bold: true
            textFormat: Text.PlainText
        }
        Text {
            Layout.fillWidth: true
            visible: !dialog.success
            text: "No subscription, no account, no card. Your load appears on the board for everyone to see."
            color: theme.muted
            font.pixelSize: 12
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: !dialog.success
            Layout.maximumHeight: dialog.success ? 0 : 99999
            visible: !dialog.success
            clip: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                width: parent.width - 12
                spacing: 8

                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 14
                    rowSpacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Pickup city *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: originField
                            objectName: "postOriginField"
                            Layout.fillWidth: true
                            placeholderText: "Detroit, MI"
                            Accessible.name: "Pickup city"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("origin") !== ""; text: dialog.fieldError("origin"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Delivery city *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: destField
                            objectName: "postDestField"
                            Layout.fillWidth: true
                            placeholderText: "Nashville, TN"
                            Accessible.name: "Delivery city"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("dest") !== ""; text: dialog.fieldError("dest"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Equipment"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        ComboBox {
                            id: equipBox
                            objectName: "postEquipmentBox"
                            Layout.fillWidth: true
                            model: dialog.equipmentOptions
                            Accessible.name: "Equipment"
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Truck length"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: lengthField
                            objectName: "postLengthField"
                            Layout.fillWidth: true
                            placeholderText: "26 ft"
                            Accessible.name: "Truck length"
                            selectByMouse: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Rate ($) *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: rateField
                            objectName: "postRateField"
                            Layout.fillWidth: true
                            placeholderText: "1200"
                            Accessible.name: "Rate in dollars"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("rate") !== ""; text: dialog.fieldError("rate"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Weight (lbs)"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: weightField
                            objectName: "postWeightField"
                            Layout.fillWidth: true
                            placeholderText: "42000"
                            Accessible.name: "Weight in pounds"
                            selectByMouse: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            spacing: 6
                            Text { text: "Miles"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                            Text { text: "Estimated live"; color: theme.muted; font.pixelSize: 10; textFormat: Text.PlainText }
                        }
                        TextField {
                            id: milesField
                            objectName: "postMilesField"
                            Layout.fillWidth: true
                            placeholderText: "540"
                            Accessible.name: "Miles"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("miles") !== ""; text: dialog.fieldError("miles"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Pickup window *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: pickupField
                            objectName: "postPickupField"
                            Layout.fillWidth: true
                            placeholderText: "Tomorrow · 08:00–14:00"
                            Accessible.name: "Pickup window"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("pickup_window") !== ""; text: dialog.fieldError("pickup_window"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Commodity"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: commodityField
                            objectName: "postCommodityField"
                            Layout.fillWidth: true
                            placeholderText: "General freight"
                            Accessible.name: "Commodity"
                            selectByMouse: true
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Company"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: companyField
                            objectName: "postCompanyField"
                            Layout.fillWidth: true
                            placeholderText: "Your company"
                            Accessible.name: "Company"
                            selectByMouse: true
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Poster phone"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: phoneField
                            objectName: "postPhoneField"
                            Layout.fillWidth: true
                            placeholderText: "(555) 000-0000"
                            Accessible.name: "Poster phone"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("broker_phone") !== ""; text: dialog.fieldError("broker_phone"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Poster email"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: emailField
                            objectName: "postEmailField"
                            Layout.fillWidth: true
                            placeholderText: "dispatch@company.com"
                            Accessible.name: "Poster email"
                            selectByMouse: true
                        }
                        Text { visible: dialog.fieldError("broker_email") !== ""; text: dialog.fieldError("broker_email"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Source ref"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: sourceField
                            objectName: "postSourceField"
                            Layout.fillWidth: true
                            placeholderText: "Load reference #"
                            Accessible.name: "Source reference"
                            selectByMouse: true
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "What are they hauling? Any dock notes?"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 58
                        TextArea {
                            id: notesField
                            objectName: "postNotesField"
                            placeholderText: "Auto parts, pickup 8am–2pm, liftgate at delivery…"
                            Accessible.name: "Notes"
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    color: theme.surfaceAlt
                    border.color: theme.border
                    border.width: 1
                    radius: 6
                    implicitHeight: noticeCol.implicitHeight + 14
                    ColumnLayout {
                        id: noticeCol
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            text: "Escrow is not live on this board; Net-30 USD settles directly between poster and carrier."
                            color: theme.warning
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "No card or wallet is needed in this app."
                            color: theme.muted
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Button {
                        id: humanCheckButton
                        objectName: "postHumanCheckButton"
                        text: "Open human check"
                        enabled: !api.busy && api.configLoaded
                        onClicked: api.beginChallenge("post_load")
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: dialog.challengeLabel()
                        color: api.challengeState === "failed" ? theme.warning : theme.muted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                    }
                }

                Text {
                    Layout.fillWidth: true
                    objectName: "postGenericError"
                    visible: api.lastError !== "" && api.lastError !== "Check the highlighted fields."
                    text: api.lastError
                    color: theme.warning
                    font.pixelSize: 12
                    font.bold: true
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: !dialog.success
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    id: postButton
                    objectName: "postSubmitButton"
                    text: api.busy ? "Posting…" : "Post free"
                    enabled: !api.busy && api.configLoaded && (!api.turnstileRequired || dialog.tokenReady)
                    onClicked: dialog.submit()
                }
                Button {
                    text: "Close"
                    onClicked: dialog.close()
                }
                Text {
                    Layout.fillWidth: true
                    text: "Trackwell Logistics is an independent US freight dispatch agency. Rates and loads are subject to confirmation."
                    color: theme.muted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            visible: dialog.success
            spacing: 10
            Text {
                Layout.fillWidth: true
                text: "Posted free — visible to everyone who opens the board"
                color: theme.accent
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                text: "One-time manage link:"
                color: theme.foreground
                font.pixelSize: 12
                font.bold: true
                textFormat: Text.PlainText
            }
            TextField {
                id: manageLinkField
                Layout.fillWidth: true
                readOnly: true
                text: api.lastManageUrl
                selectByMouse: true
                Accessible.name: "One-time manage link"
            }
            RowLayout {
                spacing: 8
                Button {
                    text: dialog.copied ? "Copied" : "Copy"
                    onClicked: {
                        manageLinkField.selectAll()
                        manageLinkField.copy()
                        dialog.copied = true
                    }
                }
                Button {
                    text: "Close"
                    onClicked: dialog.close()
                }
            }
            Text {
                Layout.fillWidth: true
                text: "Trackwell Logistics is an independent US freight dispatch agency. Rates and loads are subject to confirmation."
                color: theme.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }
    }
}
