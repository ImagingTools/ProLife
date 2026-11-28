import QtQuick 2.0
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtlicgui 1.0
import imtauthgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtnotifygui 1.0
import imtassistgui 1.0
import prolifeqml 1.0

ApplicationMain {
	id: window;
	
	useWebSocketSubscription: true;
	// canRecoveryPassword: false;
	authConnectionState: pumaConnectionChecker.status

	property GqlBasedNotificationApiClient notificationApiClient: GqlBasedNotificationApiClient {}

	// The AI assistant: the button in the top panel, the side panel and the page "Assistant" of the administration
	// appear while it is enabled for the organization.
	GqlBasedAssistantController {
		id: assistantController;
	}

	Component.onCompleted: {
		NotificationTypeRegistry.registerRoute("SupportTicket", "Tickets/Ticket/{id}")
		NotificationTypeRegistry.registerRoute("Tenant", "Tenants/Tenant/{id}")
		NotificationTypeRegistry.registerRoute("TenantContract", "Tenants/Contract/{id}")
		NotificationCenter.pageRoute = "Notifications"
		NotificationCenter.apiClient = window.notificationApiClient
		AssistantCenter.controller = assistantController
	}

	WebSocketConnectionChecker {
		id: pumaConnectionChecker;
		gqlCommandId: "PumaWsConnection";
		subscriptionManager: window.subscriptionManager;
	}

	Connections {
		target: AuthorizationController;

		// The editors fill the catalog caches; the next user must not see them
		function onLoggedOut(){
			CachedFeatureCollection.clearModel();
			CachedProductCollection.clearModel();
			CachedLicenseCollection.clearModel();
		}
	}
}

