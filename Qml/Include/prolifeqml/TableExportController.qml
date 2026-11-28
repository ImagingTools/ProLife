import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import Qt.labs.platform 1.1 as QLP
import imtbaseImtCollectionSdl 1.0
import prolifeCollectionExportSdl 1.0

// Export of the table of a collection view to an Excel (XLSX) or CSV file.
// The server writes one row per document with all fields of the document;
// the filter and sorting of the table are sent along.
Item {
	id: controller

	// RemoteCollectionView whose table is exported
	property var collectionView: null

	// ID of the command in the toolbar of the table
	readonly property string exportCommandId: "ExportTable"

	function exportTable(){
		if (!controller.collectionView){
			return
		}

		ModalDialogManager.openDialog(formatPopupMenuDialogComp, {})
	}

	function requestExport(format){
		exportInput.m_collectionId = controller.collectionView.collectionId
		exportInput.m_format = format

		viewParams.m_offset = 0
		viewParams.m_count = -1
		try {
			viewParams.m_filterModel = controller.collectionView.collectionFilter
		}
		catch (error){
			console.warn("TableExportController: the filter of the table is not sent", error)
		}

		exportInput.m_viewParams = viewParams

		Events.sendEvent("StartLoading")
		exportRequest.send(exportInput)
	}

	function saveFile(fileName, base64Data){
		_private.fileName = fileName
		_private.base64Data = base64Data

		if (Qt.platform.os === "web"){
			// in the browser the file is downloaded under its name
			fileIO.source = fileName
			fileIO.write(Qt.atob(base64Data))
			_private.clear()

			return
		}

		fileDialogSave.currentFile = "file:///" + fileName
		fileDialogSave.nameFilters = fileName.toLowerCase().endsWith(".csv") ?
					[qsTr("CSV files (*.csv)"), qsTr("All files (*)")] :
					[qsTr("Excel files (*.xlsx)"), qsTr("All files (*)")]
		fileDialogSave.open()
	}

	QtObject {
		id: _private

		property string fileName: ""
		property string base64Data: ""

		function clear(){
			fileName = ""
			base64Data = ""
		}
	}

	PopupMenuModel {
		id: formatPopupMenuModel

		Component.onCompleted: {
			addItem("xlsx", qsTr("Excel (XLSX)"), "", true)
			addItem("csv", qsTr("CSV"), "", true)
		}
	}

	Component {
		id: formatPopupMenuDialogComp

		PopupMenuDialog {
			itemWidth: 180
			model: formatPopupMenuModel
			centered: true
			hiddenBackground: false

			onFinished: {
				if (commandId === "xlsx" || commandId === "csv"){
					controller.requestExport(commandId)
				}
			}
		}
	}

	CollectionViewParams {
		id: viewParams
	}

	CollectionExportInput {
		id: exportInput
	}

	GqlSdlRequestSender {
		id: exportRequest

		gqlCommandId: ProlifeCollectionExportSdlCommandIds.s_exportCollection

		sdlObjectComp: Component {
			CollectionExportPayload {
				onFinished: {
					Events.sendEvent("StopLoading")

					if (m_data === ""){
						PopupManager.addErrorMessage(qsTr("The table could not be exported"), true)

						return
					}

					if (m_isTruncated){
						PopupManager.addWarningMessage(qsTr("Only the first %1 rows were exported").replace("%1", m_rowCount), true)
					}

					controller.saveFile(m_fileName, m_data)
				}
			}
		}

		function onError(message, type){
			Events.sendEvent("StopLoading")
			PopupManager.addErrorMessage(qsTr("The table could not be exported") + (message ? ": " + message : ""), true)
		}
	}

	property FileIO fileIO: FileIO {}

	QLP.FileDialog {
		id: fileDialogSave

		title: qsTr("Save the exported table")
		fileMode: QLP.FileDialog.SaveFile

		onAccepted: {
			let filePath = fileDialogSave.file.toString()
			filePath = filePath.replace(/^file:\/{2,3}/, Qt.platform.os === "windows" ? "" : "/")
			filePath = decodeURIComponent(filePath)

			controller.fileIO.source = filePath
			controller.fileIO.write(Qt.atob(_private.base64Data))
			_private.clear()

			PopupManager.addSuccessMessage(qsTr("The table was exported"), true)
		}

		onRejected: {
			_private.clear()
		}
	}
}
