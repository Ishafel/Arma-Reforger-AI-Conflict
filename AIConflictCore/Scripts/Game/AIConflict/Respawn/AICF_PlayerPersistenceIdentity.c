// Direct-connect players without a backend identity use the native nonpersistent audit path.
[BaseContainerProps(category: "Respawn")]
modded class SCR_SpawnLogic
{
	override void OnPlayerAuditSuccess_S(int playerId)
	{
		if (Replication.IsServer() && m_Persistence && playerId > 0 &&
			GetGame().GetBackendApi().GetPlayerIdentityId(playerId).IsEmpty())
		{
			SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
			SCR_PersistenceSystem persistence = m_Persistence;
			bool stopped = false;
			if (controller)
				stopped = persistence.StopTracking(controller, false);

			// The native audit registers spawn eligibility before checking persistence.
			m_Persistence = null;
			super.OnPlayerAuditSuccess_S(playerId);
			m_Persistence = persistence;
			PrintFormat("[AICF][PLAYER_PERSISTENCE_SESSION_IDENTITY] player=%1 backend_identity_empty=1 tracking_released=%2 persistent_data_removed=0 spawn_eligible=%3",
				playerId, stopped, CanRequestSpawn_S(playerId));
			return;
		}
		super.OnPlayerAuditSuccess_S(playerId);
	}
}
