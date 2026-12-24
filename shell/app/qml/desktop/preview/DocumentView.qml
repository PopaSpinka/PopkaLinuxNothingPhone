import QtQuick
import Naomi.Ui as Ui
import QtQuick.Pdf
import QtQuick.Controls
import ".."

Item {
    id: view
    property var info: ({})
    clip: true

    PdfMultiPageView {
        anchors.fill: parent
        visible: view.info.kind === "pdf"
        document: PdfDocument {
            id: pdf
            source: view.info.kind === "pdf" ? "file://" + encodeURIComponent(view.info.path).replace(/%2F/g, "/") : ""
        }
        renderScale: pdf.maxPageWidth > 0 ? Math.max(0.1, (width - 24) / pdf.maxPageWidth) : 1
    }
    Text {
        anchors.centerIn: parent
        visible: view.info.kind === "pdf" && pdf.status === PdfDocument.Error
        color: DeskStyle.text
        font.family: DeskStyle.sans
        text: Ui.Lang.t("Не удалось открыть PDF", "Could not open the PDF")
    }
    Flickable {
        id: scroll
        anchors.fill: parent
        anchors.margins: 20
        clip: true
        visible: view.info.kind === "text"
        contentWidth: width
        contentHeight: body.height
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Text {
            id: body
            width: parent.width - 16
            color: DeskStyle.text
            font.family: DeskStyle.mono
            font.pixelSize: 16
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: view.info.kind === "text" ? naomiPreview.readText(view.info.path) : ""
            onTextChanged: scroll.contentY = 0
        }
    }
}
