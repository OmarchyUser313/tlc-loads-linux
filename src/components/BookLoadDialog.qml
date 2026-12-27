import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: dialog
    objectName: "bookDialog"
    modal: true
    closePolicy: Popup.NoAutoClose
    width: 680
    height: dialog.success ? 330 : Math.min(680, parent ? parent.height - 24 : 660)
    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0

    property var load: null
    property bool success: false
    property bool tokenReady: api.challengeState !== "" && api.hasFreshToken("dispatch_request")
    property string requestStatus: ""
    property string errorTrigger: api.lastError + "|" + api.lastErrorCode + "|" + api.errorDetails.length

    function fieldError(field) {
        var trigger = dialog.errorTrigger
        return trigger !== "" ? api.errorFor(field) : ""
    }
    function resetForm() {
        carrierField.text = ""
        contactField.text = ""
        mcField.text = ""
        equipField.text = load && load.equip ? load.equip : ""
        notesField.text = ""
        dialog.success = false
        dialog.requestStatus = ""
        api.clearErrors()
        api.cancelChallenge()
    }
    function openForLoad(selected) {
        if (!selected || selected.status !== "open") return
        load = selected
        resetForm()
        open()
        if (!api.configLoaded) api.loadConfig()
    }
    function submit() {
        if (!load) return
        api.requestDispatch({
            load_id: Number(load.id),
            carrier_name: carrierField.text,
            contact: contactField.text,
            mc_dot: mcField.text,
            equipment: equipField.text,
            notes: notesField.text
        })
    }
    function challengeLabel() {
        if (api.challengeState === "waiting") return "Complete the human check in your browser, then return here."
        if (api.challengeState === "ready") return "Human check complete."
        if (api.challengeState === "failed") return api.lastError !== "" ? api.lastError : "Human check failed. Try again."
        return ""
    }
    function approverLabel() {
        return api.lastRequiredApprover === "nicholas" ? "Approval: Nicholas Trackwell" : "Approval: dispatch desk"
    }
    function statusLabel(status) {
        if (status === "submitted") return "Submitted — pending dispatch desk review"
        if (status === "under_review") return "Under review"
        if (status === "needs_info") return "More information needed"
        if (status === "approved_for_dispatch") return "Approved for dispatch — rate still requires confirmation"
        if (status === "dispatched") return "Dispatched"
        if (status === "declined") return "Declined"
        if (status === "cancelled_by_carrier") return "Cancelled by carrier"
        return status
    }

    Connections {
        target: api
        function onDispatchSucceeded(id, requiredApprover) {
            dialog.success = true
            dialog.requestStatus = "Submitted — pending dispatch desk review"
        }
        function onDispatchStatusFetched(status) {
            dialog.requestStatus = dialog.statusLabel(status)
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
            text: "Request Trackwell Dispatch"
            color: theme.foreground
            font.pixelSize: 22
            font.bold: true
            textFormat: Text.PlainText
        }
        Text {
            Layout.fillWidth: true
            visible: !dialog.success
            text: "6% of linehaul only, charged once when you ask us to dispatch."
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

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "Load *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                    TextField {
                        id: loadField
                        Layout.fillWidth: true
                        readOnly: true
                        text: dialog.load ? (dialog.load.origin + " → " + dialog.load.dest) : ""
                        Accessible.name: "Load"
                        selectByMouse: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "Carrier name *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                    TextField {
                        id: carrierField
                        objectName: "bookCarrierField"
                        Layout.fillWidth: true
                        placeholderText: "Your carrier name"
                        Accessible.name: "Carrier name"
                        selectByMouse: true
                    }
                    Text { visible: dialog.fieldError("carrier_name") !== ""; text: dialog.fieldError("carrier_name"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "Contact *"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                    TextField {
                        id: contactField
                        objectName: "bookContactField"
                        Layout.fillWidth: true
                        placeholderText: "Name · phone · email"
                        Accessible.name: "Contact"
                        selectByMouse: true
                    }
                    Text { visible: dialog.fieldError("contact") !== ""; text: dialog.fieldError("contact"); color: theme.warning; font.pixelSize: 10; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "MC / DOT"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: mcField
                            objectName: "bookMcField"
                            Layout.fillWidth: true
                            placeholderText: "MC or DOT"
                            Accessible.name: "MC or DOT"
                            selectByMouse: true
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { text: "Equipment"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                        TextField {
                            id: equipField
                            objectName: "bookEquipField"
                            Layout.fillWidth: true
                            placeholderText: "Equipment"
                            Accessible.name: "Equipment"
                            selectByMouse: true
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { text: "Notes"; color: theme.foreground; font.pixelSize: 12; font.bold: true; textFormat: Text.PlainText }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 72
                        TextArea {
                            id: notesField
                            objectName: "bookNotesField"
                            placeholderText: "Availability, truck details, questions"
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
                        text: "Open human check"
                        enabled: !api.busy && api.configLoaded
                        onClicked: api.beginChallenge("dispatch_request")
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
                    objectName: "bookSubmitButton"
                    text: api.busy ? "Sending…" : "Request dispatch"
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
            spacing: 8
            Text {
                Layout.fillWidth: true
                text: "Submitted — pending dispatch desk review."
                color: theme.accent
                font.pixelSize: 20
                font.bold: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                text: dialog.approverLabel()
                color: theme.foreground
                font.pixelSize: 13
                font.bold: true
                textFormat: Text.PlainText
            }
            Text {
                Layout.fillWidth: true
                text: dialog.requestStatus
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
            RowLayout {
                spacing: 8
                Button {
                    text: "Track request status"
                    enabled: !api.busy && api.lastDispatchId >= 1 && api.lastRequestToken !== ""
                    onClicked: if (api.lastDispatchId >= 1 && api.lastRequestToken !== "")
                                   api.checkDispatchStatus(api.lastDispatchId, api.lastRequestToken)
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
