import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtdocgui 1.0
import prolifeOrdersSdl 1.0

RemoteCollectionView {
	id: container;
	visibleMetaInfo: false;
	collectionId: "Orders";
	documentCollectionFilter: null

	permissionPaths: ({
		"OrdersList": "/OrderManagement/View"
	})

	commandsDelegateComp: Component {DocumentCollectionViewDelegate {
			revisionsPermissionPath: "/OrderManagement/Revisions";
			collectionView: container;
			documentTypeIds: ["Order"]
			documentViewsComp: [orderEditorComp]
			documentViewTypeIds: ["OrderEditor"]
			documentValidatorsComp: [orderValidatorComp]
			documentDataControllersComp: [dataControllerComp]

			function setupContextMenu(){
				let commandsController = collectionView.commandsController;
				if (commandsController){
					contextMenuModel.clear();
					
					let canEdit = commandsController.commandExists("Edit");
					let canRemove = commandsController.commandExists("Remove");
					
					if (canEdit){
						let index = contextMenuModel.insertNewItem();
						
						contextMenuModel.setData("id", "Edit", index);
						contextMenuModel.setData("name", qsTr("Edit"), index);
						contextMenuModel.setData("icon", "Icons/Edit", index);
					}
					
					if (canRemove){
						let index = contextMenuModel.insertNewItem();
						
						contextMenuModel.setData("id", "Remove", index);
						contextMenuModel.setData("name", qsTr("Remove"), index);
						contextMenuModel.setData("icon", "Icons/Delete", index);
					}
					
					let ok = PermissionsController.checkPermission("/OrderManagement/Edit/Change/Description");
					if (ok){
						let index = contextMenuModel.insertNewItem();
						
						contextMenuModel.setData("id", "SetDescription", index);
						contextMenuModel.setData("name", qsTr("Set Description"), index);
						contextMenuModel.setData("icon", "", index);
					}
					
					contextMenuModel.refresh();
				}
			}
		}
	}
	
	Component.onCompleted: {
		table.setSortingInfo(OrderItemTypeMetaInfo.s_timeStamp, "DESC");
		registerFieldFilterDelegate("Customers", customersDelegateFilterComp)
	}

	NavigableItem {
		paths: ["<order-filter>"]
		parentSegment: container.collectionId
		onActivated: {
			let documentManager = MainDocumentService.getDocumentService(container.collectionId)
			if (documentManager){
				let docManagerView = documentManager.getActiveView()
				if (docManagerView){
					docManagerView.setCurrentTabIndex(0)
				}
			}

			container.filterMenu.clearAllFilters(true)

			if (params.timeFilter){
				let timeFilterDelegate = container.filterMenu.getFilterDelegate("DateFilter")
				timeFilterDelegate.setTimeUnit(params.timeFilter.mode, params.timeFilter.unit, true)
			}

			if (params.customerId !== undefined && params.customerId !== ""){
				let customersFilterDelegate = container.filterMenu.getFilterDelegate("Customers")
				customersFilterDelegate.setSelectedId(params.customerId, params.customerName, true)
			}

			container.table.setSortingInfo(OrderItemTypeMetaInfo.s_timeStamp, "DESC")
			container.filterMenu.filterChanged()
		}
	}

	Component {
		id: customersDelegateFilterComp

		CustomerFilterDelegate {
			objectName: "CustomersFilter"
		}
	}

	Component {
		id: orderEditorComp;
		
		OrderEditor {
			id: orderEditor;
			
			commandsDelegateComp: Component {ViewCommandsDelegateBase {
					view: orderEditor;
				}
			}
			
			onOrderDataChanged: {
				if (orderData !== null && container.commandsDelegate.documentManager){
					isNew = container.commandsDelegate.documentManager.documentIsNew(orderData.m_id)
					checkPermissions()
				}
			}
			
			commandsControllerComp: Component { GqlBasedCommandsController {
					typeId: "Order";
				}
			}
		}
	}
	
	Component {
		id: orderValidatorComp;
		
		OrderValidator {}
	}
	
	Component {
		id: dataControllerComp;
		
		GqlRequestDocumentDataController {
			id: requestDocumentDataController
			
			property OrderData orderData: documentModel;
			
			gqlGetCommandId: ProlifeOrdersSdlCommandIds.s_orderItem;
			gqlUpdateCommandId: ProlifeOrdersSdlCommandIds.s_orderUpdate;
			gqlAddCommandId: ProlifeOrdersSdlCommandIds.s_orderAdd;
			
			getPermissionPath: "/OrderManagement/View";
			addPermissionPath: "/OrderManagement/Edit/Add";
			updatePermissionPath: "/OrderManagement/Edit/Change";
			
			typeId: "Order";
			documentName: orderData ? orderData.m_orderId: "";
			documentDescription: orderData ? orderData.m_description: "";
			
			onSaved: {
				let orderProductsModel = documentModel.m_orderProducts;
				for (let i = 0; i < orderProductsModel.count; i++){
					let productItem = orderProductsModel.get(i).item;
					if (productItem.m_isNew){
						productItem.m_isNew = false;
						
						orderProductsModel.set(i, {item: productItem})
					}
				}
			}
			
			documentModelComp: Component {
				OrderData {}
			}
		}
	}

	TableExportController {
		id: tableExportController

		collectionView: container
	}

	Connections {
		target: container.commandsDelegate

		function onCommandActivated(commandId){
			if (commandId === tableExportController.exportCommandId){
				tableExportController.exportTable()
			}
		}
	}
}


