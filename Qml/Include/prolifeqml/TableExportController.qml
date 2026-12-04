import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import Qt.labs.platform 1.1 as QLP
import imtbaseImtBaseTypesSdl 1.0
import prolifeCollectionExportSdl 1.0

// Export of the table of a collection view to an Excel (XLSX) or CSV file.
// The server uses the visible columns and selection params of the table
// and the headers of its list query (e.g. the sharing scope) are sent along.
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
		let columns = controller.getVisibleColumnIds()
		if (!columns.length){
			PopupManager.addErrorMessage(qsTr("The table could not be exported"), true)
			return
		}

		exportInput.m_collectionId = controller.collectionView.collectionId
		exportInput.m_format = format
		exportInput.m_columnIds = columns

		// the same selection params as in the list query of the table (see CollectionView)
		let paramsSet = paramsSetComp.createObject(controller)
		paramsSetController.paramsSet = paramsSet

		let filterMenu = controller.collectionView.filterMenu
		if (filterMenu){
			for (let filterKey in filterMenu.registeredFilters){
				if (filterMenu.enabledFilters[filterKey]){
					let filterModel = filterMenu.registeredFilters[filterKey]
					if (filterModel){
						paramsSetController.addParam(filterKey, filterKey, "", "", filterModel.toJson())
					}
				}
			}
		}

		exportInput.m_selectionParams = paramsSet.hasParameters() ? paramsSet : null

		Events.sendEvent("StartLoading")
		exportRequest.send(exportInput)

		exportInput.m_selectionParams = null
		paramsSetController.paramsSet = null
		paramsSet.destroy()
	}

	function getVisibleColumnIds(){
		let table = controller.collectionView.table
		let columns = []
		if (table && table.headers){
			for (let i = 0; i < table.headers.getItemsCount(); i++){
				let id = table.getHeaderId(i)
				if (id && id !== "n" && table.widthDecoratorDynamic.getData("Width", i) !== 0){
					columns.push(id)
				}
			}
		}

		return columns
	}

	function saveFile(fileName, base64Data){
		if (Qt.platform.os === "web"){
			fileIO.source = fileName
			fileIO.write(Functions.decodeBase64(base64Data))

			return
		}

		fileDialogSave.base64Data = base64Data
		fileDialogSave.currentFile = "file:///" + fileName
		fileDialogSave.defaultSuffix = fileName.toLowerCase().endsWith(".csv") ? "csv" : "xlsx"
		fileDialogSave.nameFilters = fileName.toLowerCase().endsWith(".csv") ?
					[qsTr("CSV files (*.csv)"), qsTr("All files (*)")] :
					[qsTr("Excel files (*.xlsx)"), qsTr("All files (*)")]
		fileDialogSave.open()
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

	ParamsSetController {
		id: paramsSetController
	}

	Component {
		id: paramsSetComp

		ParamsSet {
		}
	}

	CollectionExportInput {
		id: exportInput
	}

	GqlSdlRequestSender {
		id: exportRequest

		gqlCommandId: ProlifeCollectionExportSdlCommandIds.s_exportCollection

		// the same headers as the list query of the table, so the same documents are exported
		function getHeaders(){
			let dataController = controller.collectionView.dataController
			return dataController ? dataController.getHeaders() : {}
		}

		sdlObjectComp: Component {
			CollectionExportPayload {
				id: payload

				onFinished: {
					Events.sendEvent("StopLoading")

					if (payload.m_data === ""){
						PopupManager.addErrorMessage(qsTr("The table could not be exported"), true)

						return
					}

					if (payload.m_isTruncated){
						PopupManager.addWarningMessage(qsTr("Only the first %1 rows were exported").replace("%1", payload.m_rowCount), true)
					}

					controller.saveFile(payload.m_fileName, payload.m_data)
				}
			}
		}

		function onError(message, type){
			Events.sendEvent("StopLoading")
			PopupManager.addErrorMessage(qsTr("The table could not be exported") + (message ? ": " + message : ""), true)
		}
	}

	FileIO {
		id: fileIO
	}

	QLP.FileDialog {
		id: fileDialogSave

		property string base64Data: ""

		title: qsTr("Save the exported table")
		fileMode: QLP.FileDialog.SaveFile

		onAccepted: {
			let filePath = fileDialogSave.file.toString()
			filePath = filePath.replace(/^file:\/{2,3}/, Qt.platform.os === "windows" ? "" : "/")
			filePath = decodeURIComponent(filePath)

			fileIO.source = filePath
			let written = fileIO.write(Functions.decodeBase64(fileDialogSave.base64Data))
			fileDialogSave.base64Data = ""
			if (written){
				PopupManager.addSuccessMessage(qsTr("The table was exported"), true)
			}
			else {
				PopupManager.addErrorMessage(qsTr("The export file could not be saved"), true)
			}
		}

		onRejected: {
			fileDialogSave.base64Data = ""
		}
	}
}
