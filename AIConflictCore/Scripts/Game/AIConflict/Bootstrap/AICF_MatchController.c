// Long-lived authoritative infantry match loop for the Stage 1 vertical slice.
class AICF_MatchController
{
	protected static AICF_MatchController s_ActiveController;
	protected static const int UPDATE_INTERVAL_MS = 1000;
	protected static const int PLAYER_ORDER_RATE_LIMIT_MS = 1000;
	protected static const int PLAYER_POINT_NAVMESH_RETRY_MS = 100;
	protected static const int PLAYER_POINT_NAVMESH_TIMEOUT_MS = 6000;
	protected static const int PLAYER_CONFIG_RATE_LIMIT_MS = 100;
	protected static const int REINFORCEMENT_RETRY_MS = 5000;
	protected static const int HEARTBEAT_INTERVAL_MS = 60000;
	protected static const int PLAYER_FACTION_RETRY_MS = 1000;
	protected static const int MAX_PLAYER_FACTION_ATTEMPTS = 120;
	protected static const int BASE_REPLAN_DELAY_MS = 1000;
	protected static const int GROUP_SPAWN_TIMEOUT_MS = 30000;
	protected static const int GROUP_SPAWN_AUDIT_INTERVAL_MS = 5000;
	protected static const float RELAY_CAPTURE_RADIUS_METERS = 30.0;
	protected static const float STUCK_WATCHDOG_IGNORE_RADIUS_METERS = 100.0;
	protected static const float POINT_DESTINATION_RADIUS_METERS = 20.0;
	// The first valid observation only starts the durability window. Two further
	// polls (three observations total) and two full reliability intervals prevent
	// a waypoint that survives one five-second boundary from being confirmed.
	protected static const int ORDER_RECOVERY_STABLE_POLLS = 2;
	protected static const int ORDER_RECOVERY_INITIAL_STABLE_OBSERVATION = 1;
	protected static const int ORDER_RELIABILITY_REPAIR_FAILURE_BUDGET = 2;
	protected static const int ORDER_RECOVERY_STABLE_INTERVALS = 2;
	protected static const int ORDER_RECOVERY_MIN_STABLE_MS = 10000;
	protected static const int FALSE_COMPLETION_ENDPOINT_BUDGET = 3;
	protected static const int FALSE_COMPLETION_REPLAN_HOLD_MS = 15000;
	protected static const float FALSE_COMPLETION_NO_PROGRESS_METERS = 2.0;
	protected static const float LONE_SURVIVOR_RETREAT_ARRIVAL_METERS = 30.0;
	protected static const int MOB_EGRESS_HARD_DEADLINE_INTERVALS = 4;
	protected static const int MOB_EGRESS_HIDDEN_RETRY_MS = 5000;
	protected static const float MOB_EGRESS_HIDDEN_HOP_STEP_METERS = 50.0;
	protected static const float MOB_EGRESS_HIDDEN_MAX_HOP_METERS = 200.0;
	protected static const float MOB_EGRESS_HIDDEN_SEARCH_RADIUS_METERS = 35.0;
	protected static const float MOB_EGRESS_MAX_THREAT_MEASURE = 0.01;

	protected bool m_bStarted;
	protected bool m_bStopped;
	protected ref AICF_AIQuotaStartup m_QuotaStartup;
	protected bool m_bSubscribed;
	protected bool m_bRosterReady;
	protected bool m_bInitialSpawnQueueSettled;
	protected bool m_bReplanScheduled;
	protected bool m_bGraphRebuildNeeded;
	protected bool m_bResultLogged;
	protected bool m_bCampaignWasRunning;
	protected bool m_bTestOrderDropInjected;
	protected bool m_bPlayerPointRetryScheduled;

	protected bool m_bObservedCapture;
	protected bool m_bObservedRetarget;
	protected bool m_bObservedRetargetWithinDeadline;
	protected bool m_bObservedReinforcement;
	protected bool m_bObservedTicketDebit;
	protected bool m_bObservedPlayerJoin;
	protected int m_iLastCaptureAtMs;
	protected int m_iOrderRecoveryAttemptSequence;
	protected int m_iOrderRecoveryAttempts;
	protected int m_iOrderRecoveries;
	protected int m_iOrderRecoveryFailures;
	protected int m_iOrderRecoverySuperseded;
	protected int m_iLastOrderRepairAccountingDelta;
	protected int m_iLastStuckRecoveryAccountingDelta;
	protected int m_iOrderBindingVerifications;
	protected int m_iOrderBindingVerificationFailures;
	protected int m_iStuckDetections;
	protected int m_iStuckRecoveries;
	protected int m_iStuckFieldHolds;
	protected int m_iDuplicateSpawnsPrevented;
	protected int m_iLifecycleAudits;
	protected int m_iStrategicBaseRevision;
	protected int m_iPlayerPointRequestSequence;
	protected FactionKey m_sObservedPlayerFaction;

	protected ref AICF_Stage1Config m_Config;
	protected ref AICF_Stage2Config m_Stage2Config;
	protected ref AICF_Stage3Config m_Stage3Config;
	protected ref AICF_Stage4Config m_Stage4Config;
	protected ref AICF_ContentProfile m_ContentProfile;
	protected ref AICF_CommandAuthorityPolicy m_CommandAuthorityPolicy;
	protected ref AICF_AICommander m_USAICommander;
	protected ref AICF_AICommander m_USSRAICommander;
	protected ref AICF_ConflictAdapter m_ConflictAdapter;
	protected ref AICF_ObjectiveGraph m_ObjectiveGraph;
	protected ref AICF_TargetSelector m_TargetSelector;
	protected ref AICF_GroupSpawner m_GroupSpawner;
	protected ref AICF_BaseBuilderService m_BaseBuilders;
	protected ref AICF_FIAPatrolService m_FIAPatrols;
	protected ref AICF_FIAGarrisonService m_FIAGarrisons;
	protected ref AICF_ConstructionPlanner m_Construction;
	protected ref AICF_LogisticsConfig m_LogisticsConfig;
	protected ref AICF_LogisticsService m_Logistics;
	protected ref AICF_GroupCohesionPolicy m_GroupCohesionPolicy;
	protected ref AICF_ManagedAILODPolicy m_ManagedAILODPolicy;
	protected ref AICF_ReinforcementSystem m_ReinforcementSystem;
	protected ref AICF_OrderPlanner m_OrderPlanner;
	protected ref AICF_VictorySystem m_VictorySystem;
	protected ref AICF_GroupMapMarkerSystem m_GroupMapMarkers;
	protected ref AICF_VehicleCoordinator m_VehicleCoordinator;
	protected ref AICF_VehicleWatchdog m_HiddenRecoveryWatchdog;
	protected ref AICF_EconomySystem m_EconomySystem;
	protected ref AICF_InfantryRecruitmentService m_InfantryRecruitment;
	protected ref AICF_EquipmentService m_EquipmentService;
	protected ref AICF_DroppedWeaponFallSafety m_DroppedWeaponFallSafety;
	protected ref AICF_SocialService m_Social;
	protected ref AICF_ManagedObservers m_ManagedObservers;
	protected ref AICF_LoadoutService m_Loadouts;
	protected ref AICF_VehiclePresetService m_VehiclePresets;
	protected ref AICF_VehicleCrewReturn m_VehicleCrewReturn;
	protected ref AICF_FactionState m_USState;
	protected ref AICF_FactionState m_USSRState;

	protected SCR_GameModeCampaign m_Campaign;
	protected SCR_CampaignFaction m_USFaction;
	protected SCR_CampaignFaction m_USSRFaction;
	protected SCR_MilitaryBaseSystem m_BaseSystem;
	protected SCR_CampaignMilitaryBaseComponent m_LastChangedBase;
	protected ref array<SCR_CampaignMilitaryBaseComponent> m_aPendingOwnerChangedBases = {};
	protected ref array<FactionKey> m_aPendingOwnerChangeOldOwners = {};
	protected ref array<FactionKey> m_aPendingOwnerChangeNewOwners = {};
	protected ref array<SCR_AIGroup> m_aSpawnAuditGroups = {};
	protected ref array<int> m_aSpawnAuditLastLoggedAtMs = {};
	protected ref array<int> m_aSpawnObserverGenerations = {};
	protected ref array<int> m_aPlayerOrderIds = {};
	protected ref array<int> m_aPlayerOrderAtMs = {};
	protected ref array<int> m_aPlayerConfigIds = {};
	protected ref array<int> m_aPlayerConfigAtMs = {};
	protected ref array<ref AICF_PlayerPointOrderRequest> m_aPendingPlayerPointOrders = {};

	protected ref array<SCR_CampaignMilitaryBaseComponent> m_aTrackedBases = {};
	protected ref array<FactionKey> m_aTrackedBaseOwners = {};

	void Start(
		SCR_GameModeCampaign campaign,
		AICF_Stage1Config immutableConfig = null,
		AICF_ContentProfile contentProfile = null,
		string mapKey = "UNKNOWN")
	{
		if (m_bStarted)
		{
			AICF_Stage1Diagnostics.Warning("CONTROLLER_DUPLICATE_SKIPPED", "Stage 1 controller is already running");
			return;
		}

		if (!GetGame() || !GetGame().InPlayMode() || !Replication.IsServer() || !campaign || !campaign.IsMaster())
		{
			m_bStarted = true;
			Fail("SERVER_AUTHORITY_REQUIRED", "Stage 1 requires a running authoritative Conflict server/master");
			return;
		}
		if (!m_QuotaStartup)
			m_QuotaStartup = AICF_AIQuotaStartup.Capture(this, campaign, immutableConfig, contentProfile, mapKey);
		if (!m_QuotaStartup)
		{
			m_bStarted = true;
			Fail("AI_QUOTA_STARTUP_UNAVAILABLE", "Original native world or stock catalog queue identity is unavailable");
			return;
		}
		AICF_EAIQuotaStartup quotaStartupState = m_QuotaStartup.Check();
		if (quotaStartupState == AICF_EAIQuotaStartup.WAIT) return;
		if (quotaStartupState == AICF_EAIQuotaStartup.BLOCKED)
		{
			string startupReason = m_QuotaStartup.GetLastReason();
			m_QuotaStartup.Cancel();
			m_QuotaStartup = null;
			m_bStarted = true;
			Fail("AI_QUOTA_STARTUP_BLOCKED", startupReason);
			return;
		}
		m_QuotaStartup.Cancel();
		m_QuotaStartup = null;
		m_bStarted = true;
		if (!AICF_Stage1Diagnostics.IsConfigured())
			AICF_Stage1Diagnostics.Configure(string.Format("stage1-%1", System.GetTickCount()));

		if (!GetGame().InPlayMode() || !Replication.IsServer() || !campaign || !campaign.IsMaster())
		{
			Fail("SERVER_AUTHORITY_REQUIRED", "Stage 1 requires a running authoritative Conflict server/master");
			return;
		}

		m_Campaign = campaign;
		s_ActiveController = this;
		m_ContentProfile = contentProfile;
		if (!m_ContentProfile)
			m_ContentProfile = AICF_ContentProfile.GetActive();
		AICF_ContentProfile.SetActive(m_ContentProfile);
		AICF_ContentDiagnostics.ProfileSelected(m_ContentProfile);
		m_Config = immutableConfig;
		if (!m_Config)
			m_Config = new AICF_Stage1Config();
		if (!m_Config.IsAICommanderModeValid())
		{
			Fail(
				"CONFIG_INVALID",
				string.Format(
					"parameter=aicfAICommanderMode value=\"%1\" allowed=BOTH,US,USSR",
					m_Config.GetInvalidAICommanderMode()));
			return;
		}
		m_CommandAuthorityPolicy = new AICF_CommandAuthorityPolicy(m_Config);
		if (!m_CommandAuthorityPolicy.IsValid())
		{
			Fail(
				"COMMAND_AUTHORITY_POLICY_INVALID",
				"Validated Stage 1 config did not produce an immutable command policy");
			return;
		}
		m_Stage2Config = new AICF_Stage2Config();
		m_Stage3Config = new AICF_Stage3Config();
		m_Stage4Config = new AICF_Stage4Config();
		AICF_Stage2Diagnostics.Configure();
		AICF_Stage3Diagnostics.Configure();
		AICF_Stage35Diagnostics.Configure();
		AICF_Stage4Diagnostics.Configure();
		m_LogisticsConfig = new AICF_LogisticsConfig();
		string logisticsError;
		if (!m_LogisticsConfig.Validate(logisticsError))
		{
			Fail("CONFIG_INVALID", logisticsError);
			return;
		}
		m_LogisticsConfig.Log();
		m_ConflictAdapter = new AICF_ConflictAdapter();
		m_ObjectiveGraph = new AICF_ObjectiveGraph();
		m_TargetSelector = new AICF_TargetSelector();
		m_GroupSpawner = new AICF_GroupSpawner(m_ContentProfile);
		m_GroupCohesionPolicy = new AICF_GroupCohesionPolicy();
		m_ManagedAILODPolicy = new AICF_ManagedAILODPolicy();
		m_ReinforcementSystem = new AICF_ReinforcementSystem();
		m_OrderPlanner = new AICF_OrderPlanner(m_CommandAuthorityPolicy);
		m_VehicleCrewReturn = new AICF_VehicleCrewReturn(m_ObjectiveGraph, m_OrderPlanner);
		m_VictorySystem = new AICF_VictorySystem();
		m_HiddenRecoveryWatchdog = new AICF_VehicleWatchdog();
		m_VehicleCoordinator = new AICF_VehicleCoordinator(
			m_Stage3Config,
			m_Campaign,
			m_ConflictAdapter,
			m_OrderPlanner,
			m_GroupCohesionPolicy,
			m_ObjectiveGraph,
			m_TargetSelector,
			m_ContentProfile);
		m_GroupMapMarkers = new AICF_GroupMapMarkerSystem();

		array<SCR_CampaignMilitaryBaseComponent> objectiveBases = {};
		array<SCR_CampaignMilitaryBaseComponent> graphBases = {};
		if (!m_ConflictAdapter.CollectBases(m_Campaign, objectiveBases, graphBases) ||
			!m_ObjectiveGraph.Build(graphBases, objectiveBases))
		{
			Fail("GRAPH_BUILD_FAILED", "Could not build the initial live Conflict graph");
			return;
		}
		m_iStrategicBaseRevision = 1;

		if (!m_ConflictAdapter.ResolveFaction(
			m_Campaign,
			SCR_ECampaignFaction.BLUFOR,
			m_ContentProfile.GetRuntimeFactionKey("US"),
			m_USFaction) ||
			!m_ConflictAdapter.ResolveFaction(
				m_Campaign,
				SCR_ECampaignFaction.OPFOR,
				m_ContentProfile.GetRuntimeFactionKey("USSR"),
				m_USSRFaction))
		{
			Fail(
				"FACTION_RESOLUTION_FAILED",
				string.Format("Content profile %1 factions are required", m_ContentProfile.GetProfileKey()));
			return;
		}

		m_USState = new AICF_FactionState(m_USFaction.GetFactionKey(), m_Config);
		m_USSRState = new AICF_FactionState(m_USSRFaction.GetFactionKey(), m_Config);
		AICF_CoopFleetDefaults.Apply(m_USState, m_Config.GetMatchRules());
		AICF_CoopFleetDefaults.Apply(m_USSRState, m_Config.GetMatchRules());
		m_Campaign.AICF_SetMatchMode(m_Config.GetMatchRules().GetMode());
		if (m_CommandAuthorityPolicy.IsAICommanderEnabled("US"))
		{
			m_USAICommander = new AICF_AICommander(
				m_USState,
				m_USFaction,
				m_CommandAuthorityPolicy,
				m_OrderPlanner,
				m_ObjectiveGraph,
				m_TargetSelector);
		}
		if (m_CommandAuthorityPolicy.IsAICommanderEnabled("USSR"))
		{
			m_USSRAICommander = new AICF_AICommander(
				m_USSRState,
				m_USSRFaction,
				m_CommandAuthorityPolicy,
				m_OrderPlanner,
				m_ObjectiveGraph,
				m_TargetSelector);
		}
		m_EconomySystem = new AICF_EconomySystem(
			m_Stage4Config,
			m_Campaign,
			m_ConflictAdapter,
			m_ObjectiveGraph,
			m_Config.GetReinforcementDelayMs());
		CacheBaseOwners(graphBases);
		m_InfantryRecruitment = new AICF_InfantryRecruitmentService(
			m_Campaign, m_OrderPlanner, m_EconomySystem, m_ObjectiveGraph, m_TargetSelector, m_GroupSpawner);
		m_InfantryRecruitment.SetRecoveryPolicy(m_HiddenRecoveryWatchdog, m_Stage3Config);
		m_EquipmentService = new AICF_EquipmentService(m_Campaign, m_OrderPlanner, m_ObjectiveGraph, m_TargetSelector, m_GroupSpawner);
		m_DroppedWeaponFallSafety = new AICF_DroppedWeaponFallSafety();
		m_DroppedWeaponFallSafety.Start(this, m_Campaign);
		m_ManagedObservers = new AICF_ManagedObservers();
		m_ManagedObservers.Start(m_Campaign);
		m_Social = new AICF_SocialService();
		m_Social.Start(m_Campaign, m_USState, m_USSRState);
		m_BaseBuilders = new AICF_BaseBuilderService();
		m_BaseBuilders.Start(m_Campaign, m_OrderPlanner, m_Config.GetMaxManagedAgents());
		m_FIAPatrols = new AICF_FIAPatrolService();
		m_FIAPatrols.Start(m_Campaign, m_ObjectiveGraph);
		m_FIAGarrisons = new AICF_FIAGarrisonService();
		m_FIAGarrisons.Start(m_Campaign, m_ObjectiveGraph);
		if (!m_FIAGarrisons.IsPlanValid())
		{
			Fail("FIA_GARRISON_PLAN_FAILED", "Check FIA_GARRISON_PLAN_REJECTED; configure a connected intermediate FIA base outside both HQ neighborhoods");
			return;
		}
		m_Construction = new AICF_ConstructionPlanner();
		m_Construction.Start(m_Campaign, m_BaseBuilders, m_EconomySystem, m_USAICommander, m_USSRAICommander);
		m_Logistics = new AICF_LogisticsService(m_Campaign, m_VehicleCoordinator, m_ObjectiveGraph, m_LogisticsConfig, m_EconomySystem);
		if (!EnsureAIWorldCapacity())
		{
			Fail("AI_WORLD_CAPACITY_UNAVAILABLE", "Validated separate quota policy could not be initialized before initial roster");
			return;
		}
		Subscribe();

		string expectedPlayerFaction = m_Config.GetExpectedPlayerFaction();
		if (expectedPlayerFaction.IsEmpty())
			expectedPlayerFaction = "ANY";

		int usAICommanderEnabled;
		int ussrAICommanderEnabled;
		if (m_CommandAuthorityPolicy.IsAICommanderEnabled("US"))
			usAICommanderEnabled = 1;
		if (m_CommandAuthorityPolicy.IsAICommanderEnabled("USSR"))
			ussrAICommanderEnabled = 1;
		string stage1ConfigLine = string.Format(
				"commander_interval_ms=%1 replacement_delay_ms=%2 initial_tickets=%3 groups_per_faction=%4 replacement_ticket_cost=%5 max_managed_agents=%6 expected_player_faction=%7 map_markers=ALWAYS_GLOBAL war_tempo_percent=%8",
				m_Config.GetCommanderIntervalMs(),
				m_Config.GetReinforcementDelayMs(),
				m_Config.GetInitialTickets(),
				AICF_Stage1Config.GROUP_SLOTS_PER_FACTION,
				m_Config.GetReplacementTicketCost(),
				m_Config.GetMaxManagedAgents(),
				expectedPlayerFaction,
				m_Config.GetWarTempoPercent());
		stage1ConfigLine += string.Format(
			" ai_commander_mode=%1 ai_commander_us=%2 ai_commander_ussr=%3",
			m_Config.GetAICommanderMode(),
			usAICommanderEnabled,
			ussrAICommanderEnabled);
		AICF_Stage1Diagnostics.Info("CONFIG", stage1ConfigLine);
		AICF_Stage1Diagnostics.Info(
			"COMMAND_AUTHORITY_SET",
			string.Format(
				"faction=US authority=%1 mode=%2",
				ResolveFactionCommandAuthorityLabel("US"),
				m_Config.GetAICommanderMode()));
		AICF_Stage1Diagnostics.Info(
			"COMMAND_AUTHORITY_SET",
			string.Format(
				"faction=USSR authority=%1 mode=%2",
				ResolveFactionCommandAuthorityLabel("USSR"),
				m_Config.GetAICommanderMode()));
		AICF_Stage2Diagnostics.Info(
			"RELIABILITY_CONFIG",
			string.Format(
				"interval_ms=%1 order_retry_ms=%2 stuck_watchdog=%3 stuck_timeout_ms=%4 stuck_progress_m=%5 max_stuck_recoveries=%6 objective_hold_timeout_ms=%7 max_concurrent_spawns=%8 require_player=%9",
				m_Stage2Config.GetReliabilityIntervalMs(),
				m_Stage2Config.GetOrderRecoveryRetryMs(),
				m_Stage2Config.GetStuckWatchdogEnabled(),
				m_Stage2Config.GetStuckTimeoutMs(),
				m_Stage2Config.GetStuckProgressMeters(),
				m_Stage2Config.GetMaxStuckRecoveries(),
				m_Stage2Config.GetObjectiveHoldTimeoutMs(),
				m_Stage2Config.GetMaxConcurrentReplacementSpawns(),
				m_Config.GetRequirePlayerForResult()));
		string stage3ConfigLine = string.Format(
			"enabled=%1 transports_per_faction=%2 armed_light_per_faction=%3 max_vehicles_per_faction=%4 boarding_timeout_ms=%5 stuck_timeout_ms=%6 progress_m=%7 motion_m=%8 objective_progress_timeout_ms=%9",
			m_Stage3Config.GetVehiclesEnabled(),
			m_Stage3Config.GetTransportVehiclesPerFaction(),
			m_Stage3Config.GetArmedLightVehiclesPerFaction(),
			m_Stage3Config.GetMaxVehiclesPerFaction(),
			m_Stage3Config.GetBoardingTimeoutMs(),
			m_Stage3Config.GetStuckTimeoutMs(),
			m_Stage3Config.GetProgressMeters(),
			m_Stage3Config.GetMotionMeters(),
			m_Stage3Config.GetObjectiveProgressTimeoutMs());
		stage3ConfigLine += string.Format(
			" boarding_approach_timeout_ms=%1 passenger_boarding_timeout_ms=%2 dismount_timeout_ms=%3",
			m_Stage3Config.GetBoardingApproachTimeoutMs(),
			m_Stage3Config.GetPassengerBoardingTimeoutMs(),
			m_Stage3Config.GetDismountTimeoutMs());
		stage3ConfigLine += string.Format(
			" max_recoveries=%1 dismount_distance_m=%2 retry_ms=%3 cleanup_delay_ms=%4 minimum_route_m=%5 maximum_reuse_distance_m=%6 maximum_spawn_distance_m=%7 cohesion_distance_m=%8",
			m_Stage3Config.GetMaxRecoveries(),
			m_Stage3Config.GetDismountDistanceMeters(),
			m_Stage3Config.GetRetryIntervalMs(),
			m_Stage3Config.GetCleanupDelayMs(),
			m_Stage3Config.GetMinimumRouteMeters(),
			m_Stage3Config.GetMaximumReuseDistanceMeters(),
			m_Stage3Config.GetMaximumSpawnDistanceMeters(),
			m_Stage3Config.GetCohesionDistanceMeters());
		stage3ConfigLine += string.Format(
			" spawn_max_attempts=%1 retry_backoff_max_ms=%2 wait_probe_interval_ms=%3 abandoned_world_pool_per_faction=%4 minimum_vehicle_request_agents=%5 cohesion_wait_timeout_ms=%6",
			m_Stage3Config.GetSpawnMaxAttempts(),
			m_Stage3Config.GetRetryBackoffMaxMs(),
			m_Stage3Config.GetWaitProbeIntervalMs(),
			m_Stage3Config.GetAbandonedWorldPoolPerFaction(),
			m_Stage3Config.GetMinimumVehicleRequestAgents(),
			m_Stage3Config.GetCohesionWaitTimeoutMs());
		stage3ConfigLine += string.Format(
			" passenger_stall_ms=%1 passenger_max_retries=%2 hidden_recovery_enabled=%3 hidden_recovery_player_radius_m=%4",
			m_Stage3Config.GetPassengerStallMs(),
			m_Stage3Config.GetPassengerMaxRetries(),
			m_Stage3Config.GetHiddenRecoveryEnabled(),
			m_Stage3Config.GetHiddenRecoveryPlayerRadiusMeters());
		AICF_Stage3Diagnostics.Info("CONFIG", stage3ConfigLine);
		bool activeForcesRolesEnabled = m_Config.GetActiveForcesRolesEnabled();
		int configuredAttackSlots = AICF_Stage1Config.LEGACY_ATTACK_SLOTS_PER_FACTION;
		int configuredDefendSlots = AICF_Stage1Config.LEGACY_DEFEND_SLOTS_PER_FACTION;
		int configuredReserveSlots = AICF_Stage1Config.LEGACY_RESERVE_SLOTS_PER_FACTION;
		if (activeForcesRolesEnabled)
		{
			configuredAttackSlots = AICF_Stage1Config.ATTACK_SLOTS_PER_FACTION;
			configuredDefendSlots = AICF_Stage1Config.DEFEND_SLOTS_PER_FACTION;
			configuredReserveSlots = AICF_Stage1Config.RESERVE_SLOTS_PER_FACTION;
		}
		string stage35ConfigLine = string.Format(
			"default_group_size=%1 groups_per_faction=%2 active_roles=%3 attack=%4 defend=%5 reserve=%6 legacy_attack=%7 legacy_defend=%8 legacy_reserve=%9",
			AICF_Stage1Config.MANAGED_GROUP_SIZE,
			AICF_Stage1Config.GROUP_SLOTS_PER_FACTION,
			activeForcesRolesEnabled,
			configuredAttackSlots,
			configuredDefendSlots,
			configuredReserveSlots,
			AICF_Stage1Config.LEGACY_ATTACK_SLOTS_PER_FACTION,
			AICF_Stage1Config.LEGACY_DEFEND_SLOTS_PER_FACTION,
			AICF_Stage1Config.LEGACY_RESERVE_SLOTS_PER_FACTION);
		stage35ConfigLine += string.Format(
			" default_full_size_groups=%1",
			AICF_Stage1Config.DEFAULT_FULL_SIZE_GROUPS_PER_FACTION);
		stage35ConfigLine += string.Format(
			" group_size_min=%1 group_size_max=%2 minimum_dwell_ms=%3 max_managed_agents=%4",
			AICF_Stage1Config.MIN_GROUP_SIZE,
			AICF_Stage1Config.MAX_GROUP_SIZE,
			m_Config.GetRoleMinimumDwellMs(),
			m_Config.GetMaxManagedAgents());
		stage35ConfigLine += string.Format(
			" target_active_vehicles_per_faction=%1 minimum_vehicle_request_agents=%2",
			m_Stage3Config.GetMaxVehiclesPerFaction(),
			m_Stage3Config.GetMinimumVehicleRequestAgents());
		AICF_Stage35Diagnostics.Info("CONFIG", stage35ConfigLine);
		string stage4ConfigLine = string.Format(
			"enabled=%1 replacement_supply_cost=%2 healthy_stock_groups=%3 healthy_pace_percent=%4 strained_pace_percent=%5 isolated_pace_percent=%6 blocked_pace_percent=%7 retry_ms=%8",
			m_Stage4Config.GetEconomyEnabled(),
			m_Stage4Config.GetReplacementSupplyCost(),
			m_Stage4Config.GetHealthyStockGroups(),
			m_Stage4Config.GetHealthyPacePercent(),
			m_Stage4Config.GetStrainedPacePercent(),
			m_Stage4Config.GetIsolatedPacePercent(),
			m_Stage4Config.GetBlockedPacePercent(),
			m_Stage4Config.GetRetryIntervalMs());
		stage4ConfigLine += string.Format(" logistics_schema=2 legacy_delivery_ignored=1 source_reserve_supplies=%1", m_Stage4Config.GetSourceReserveSupplies());
		AICF_Stage4Diagnostics.Info("CONFIG", stage4ConfigLine);
		if (m_Stage2Config.HasTestDropOrder())
		{
			AICF_Stage2Diagnostics.Warning(
				"TEST_HOOK_CONFIGURED",
				string.Format(
					"action=DROP_ORDER faction=%1 slot=%2 at_ms=%3",
					m_Stage2Config.GetTestDropOrderFaction(),
					m_Stage2Config.GetTestDropOrderSlot(),
					m_Stage2Config.GetTestDropOrderAtMs()));
		}
		AICF_Stage1Diagnostics.Info(
			"MATCH_START",
			string.Format("map=%1 factions=US,USSR", mapKey));
		SyncTickets();
		SyncStage4State();
		m_EconomySystem.ProbeInitialSupplies();

		if (!SpawnInitialRoster(m_USState, m_USFaction) || !SpawnInitialRoster(m_USSRState, m_USSRFaction))
		{
			if (m_bStopped || s_ActiveController != this) return;
			Fail("INITIAL_ROSTER_FAILED", "All scenario-managed groups must be created");
			return;
		}

		if (m_bStopped || s_ActiveController != this) return;
		GetGame().GetCallqueue().CallLater(Update, UPDATE_INTERVAL_MS, true);
		GetGame().GetCallqueue().CallLater(CommanderTick, m_Config.GetCommanderIntervalMs(), true);
		GetGame().GetCallqueue().CallLater(ReliabilityTick, m_Stage2Config.GetReliabilityIntervalMs(), true);
		GetGame().GetCallqueue().CallLater(Heartbeat, HEARTBEAT_INTERVAL_MS, true);
	}

	// Read-only owner fence, доступный также до aggregate roster readiness.
	bool IsAIQuotaOwnerCurrent(SCR_AIWorld world)
	{
		return Replication.IsServer() && m_bStarted && !m_bStopped && s_ActiveController == this &&
			m_Campaign && m_Campaign.IsMaster() && GetGame() && world && GetGame().GetAIWorld() == world;
	}

	bool IsAIQuotaSlotCurrent(AICF_FactionState state, AICF_GroupSlot slot)
	{
		return GetGame() && IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) && state && slot &&
			(state == m_USState || state == m_USSRState) && state.GetSlot(slot.GetSlotId()) == slot;
	}

	bool IsAIQuotaStartupCurrent(AICF_AIQuotaStartup startup)
	{
		return Replication.IsServer() && startup && m_QuotaStartup == startup && !m_bStarted && !m_bStopped &&
			(!s_ActiveController || s_ActiveController == this || s_ActiveController.m_bStopped);
	}

	bool OwnsAIQuotaLogisticsWorker(AICF_LogisticsWorker worker)
	{
		return GetGame() && IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) &&
			m_Logistics && m_Logistics.OwnsAIQuotaWorker(worker);
	}

	bool OwnsAIQuotaGarrison(AICF_FIAGarrison garrison)
	{
		return GetGame() && IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) &&
			m_FIAGarrisons && m_FIAGarrisons.OwnsAIQuotaGarrison(garrison);
	}

	bool OwnsAIQuotaPatrol(AICF_FIAPatrol patrol)
	{
		return GetGame() && IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) &&
			m_FIAPatrols && m_FIAPatrols.OwnsAIQuotaPatrol(patrol);
	}

	bool IsAIQuotaVehicleTripCurrent(AICF_TransportTrip trip)
	{
		if (!GetGame() || !IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) ||
			!trip || !trip.IsValid() || trip.IsTerminal() || !m_VehicleCoordinator || !trip.GetAssignment()) return false;
		AICF_FactionState state;
		if (m_USState && m_USState.GetFactionKey() == trip.GetFactionKey()) state = m_USState;
		else if (m_USSRState && m_USSRState.GetFactionKey() == trip.GetFactionKey()) state = m_USSRState;
		if (!state) return false;
		AICF_GroupSlot slot = state.GetSlot(trip.GetSlotId());
		return slot && slot.GetGroup() == trip.GetAssignment().GetGroup() &&
			slot.GetSpawnGeneration() == trip.GetGroupGeneration() && m_VehicleCoordinator.GetTrip(slot) == trip;
	}

	// Composition проверяет actual service membership; bucket не выводится из
	// фракции. Это доступно до aggregate readiness и не выдаёт READY/приказ.
	bool OwnsAIQuotaGroupContext(AICF_AIQuotaGroupOwner record)
	{
		if (!record || !GetGame() || !IsAIQuotaOwnerCurrent(SCR_AIWorld.Cast(GetGame().GetAIWorld())) ||
			record.m_Controller != this || !record.m_Group || record.m_iGeneration <= 0)
			return false;
		SCR_AIGroup group = record.m_Group;
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.SLOT)
		{
			AICF_FactionState state = record.m_FactionState;
			AICF_GroupSlot slot = record.m_Slot;
			return state && (state == m_USState || state == m_USSRState) && slot &&
				state.GetSlot(slot.GetSlotId()) == slot && slot.GetGroup() == group &&
				slot.GetSpawnGeneration() == record.m_iGeneration;
		}
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.DONOR)
		{
			AICF_InfantryRecruitmentOrder recruit = record.m_Recruit;
			return m_InfantryRecruitment && recruit && m_InfantryRecruitment.IsCurrentOrder(recruit) &&
				recruit.m_Donor == group && recruit.m_DonorId == record.m_GroupId &&
				recruit.m_iGeneration == record.m_iGeneration && recruit.m_iToken == record.m_iRequestToken;
		}
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.BUILDER)
		{
			AICF_BaseBuilder builder = record.m_Builder;
			return m_BaseBuilders && m_BaseBuilders.OwnsAIQuotaBuilder(builder) && builder.m_Group == group &&
				builder.m_GroupId == record.m_GroupId && builder.m_iGeneration == record.m_iGeneration;
		}
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.LOGISTICS)
		{
			AICF_LogisticsWorker worker = record.m_Logistics;
			return m_Logistics && m_Logistics.OwnsAIQuotaWorker(worker) && worker.m_Group == group &&
				worker.m_GroupId == record.m_GroupId && worker.m_iGeneration == record.m_iGeneration;
		}
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.FIA_GARRISON || record.m_Kind == AICF_EAIQuotaGroupOwner.FIA_DESANT)
		{
			AICF_FIAGarrison garrison = record.m_Garrison;
			if (!m_FIAGarrisons || !m_FIAGarrisons.OwnsAIQuotaGarrison(garrison) || garrison.m_iGeneration != record.m_iGeneration)
				return false;
			if (record.m_Kind == AICF_EAIQuotaGroupOwner.FIA_DESANT)
				return garrison.m_DesantGroup == group && garrison.m_DesantGroupId == record.m_GroupId;
			return garrison.m_Group == group && garrison.m_GroupId == record.m_GroupId;
		}
		if (record.m_Kind == AICF_EAIQuotaGroupOwner.FIA_PATROL)
		{
			AICF_FIAPatrol patrol = record.m_Patrol;
			return m_FIAPatrols && m_FIAPatrols.OwnsAIQuotaPatrol(patrol) && patrol.m_Group == group &&
				patrol.m_GroupId == record.m_GroupId && patrol.m_iGeneration == record.m_iGeneration;
		}
		return false;
	}

	bool CollectAIQuotaFleets(array<AICF_FactionFleet> fleets, array<AICF_EAIQuotaBucket> roles)
	{
		if (!Replication.IsServer() || !GetGame() || !m_Campaign || !m_Campaign.IsMaster() || !fleets || !roles) return false;
		fleets.Clear();
		roles.Clear();
		AICF_FleetRegistry registry;
		if (m_VehicleCoordinator) registry = m_VehicleCoordinator.GetAIQuotaFleetRegistry();
		if (registry)
		{
			if (registry.GetFleetCount() > AICF_AIQuotaMath.MAX_TOTAL_UNITS) return false;
			for (int index; index < registry.GetFleetCount(); index++)
			{
				AICF_FactionFleet fleet = registry.GetFleet(index);
				if (!fleet || fleets.Contains(fleet)) return false;
				fleets.Insert(fleet);
				roles.Insert(AICF_EAIQuotaBucket.FLEET);
			}
		}
		array<AICF_FactionFleet> fia = {};
		if (m_FIAGarrisons && m_FIAGarrisons.GetAIQuotaFleet()) fia.Insert(m_FIAGarrisons.GetAIQuotaFleet());
		if (m_FIAPatrols && m_FIAPatrols.GetAIQuotaFleet()) fia.Insert(m_FIAPatrols.GetAIQuotaFleet());
		foreach (AICF_FactionFleet initialFleet : fia)
		{
			if (!initialFleet || fleets.Contains(initialFleet)) return false;
			fleets.Insert(initialFleet);
			roles.Insert(AICF_EAIQuotaBucket.FIA_EXTRA);
		}
		return fleets.Count() == roles.Count();
	}

	protected bool EnsureAIWorldCapacity()
	{
		SCR_AIWorld world = SCR_AIWorld.Cast(GetGame().GetAIWorld());
		if (!world || !m_Config || !m_Stage3Config || !m_Campaign || !m_Campaign.GetBaseManager() ||
			!m_BaseBuilders || !m_FIAPatrols || !m_FIAGarrisons) return false;
		array<SCR_CampaignMilitaryBaseComponent> bases = {};
		m_Campaign.GetBaseManager().GetBases(bases);
		if (bases.IsEmpty() || bases.Count() > 512) return false;
		array<SCR_CampaignMilitaryBaseComponent> distinct = {};
		foreach (SCR_CampaignMilitaryBaseComponent base : bases)
		{
			if (!base || !base.GetOwner() || distinct.Contains(base)) return false;
			distinct.Insert(base);
		}
		int patrolUnits = m_FIAPatrols.GetAIQuotaPlanUnits();
		int garrisonUnits = m_FIAGarrisons.GetAIQuotaPlanUnits();
		int fiaUnits;
		if (patrolUnits < 0 || garrisonUnits < 0 ||
			!AICF_AIQuotaMath.AddBounded(patrolUnits, garrisonUnits, AICF_AIQuotaMath.MAX_TOTAL_UNITS, fiaUnits)) return false;
		AICF_AIWorldQuotaService quota = world.AICF_PrepareQuotaService();
		return quota && quota.Initialize(this, m_Config.GetMaxManagedAgents(), bases.Count(),
			m_Stage3Config.GetMaxVehiclesPerFaction() * 2, fiaUnits) && quota.InstallNativeFloor();
	}

	static AICF_MatchController GetActiveController()
	{
		return s_ActiveController;
	}

	bool OwnsDroppedWeaponFallSafety(AICF_DroppedWeaponFallSafety safety)
	{
		return safety && m_DroppedWeaponFallSafety == safety && m_bStarted && !m_bStopped && s_ActiveController == this;
	}

	// Только чтение актуального владельца; policy не кеширует slot/group identity.
	AICF_GroupSlot FindManagedInfantrySlot(SCR_AIGroup group)
	{
		if (!Replication.IsServer() || !m_bStarted || m_bStopped || s_ActiveController != this || !m_bRosterReady || !group)
			return null;
		AICF_GroupSlot slot;
		if (m_USState)
			slot = m_USState.FindSlotByGroup(group);
		if (!slot && m_USSRState)
			slot = m_USSRState.FindSlotByGroup(group);
		return slot;
	}

	AICF_TransitMoveFailure ReportVehicleTransitMoveFailure(SCR_AIGroup group,
		SCR_AIGroupUtilityComponent utility, int result, int handler, bool related, vector location)
	{
		AICF_GroupSlot slot;
		AICF_VehicleCoordinator coordinator;
		SCR_CampaignFaction faction;
		if (!ResolveVehicleSpawnApproachOwner(group, slot, coordinator, faction)) return null;
		return coordinator.ReportTransitMoveFailure(slot, utility, result, handler, related, location);
	}

	AICF_SpawnApproachFailure ReportVehicleSpawnApproachFailure(SCR_AIGroup group,
		SCR_AIGroupUtilityComponent utility, AIActionBase action, AIWaypoint waypoint, vector location)
	{
		AICF_GroupSlot slot;
		AICF_VehicleCoordinator coordinator;
		SCR_CampaignFaction faction;
		if (!ResolveVehicleSpawnApproachOwner(group, slot, coordinator, faction)) return null;
		return coordinator.ReportSpawnApproachFailure(slot, faction, utility, action, waypoint, location, m_iStrategicBaseRevision);
	}

	protected bool ResolveVehicleSpawnApproachOwner(SCR_AIGroup group, out AICF_GroupSlot slot,
		out AICF_VehicleCoordinator coordinator, out SCR_CampaignFaction faction)
	{
		if (!Replication.IsServer() || !m_bStarted || !m_bRosterReady || !m_VehicleCoordinator || !group) return false;
		slot = FindManagedInfantrySlot(group);
		if (!slot) return false;
		if (m_USState && m_USState.FindSlotByGroup(group) == slot) faction = m_USFaction;
		else if (m_USSRState && m_USSRState.FindSlotByGroup(group) == slot) faction = m_USSRFaction;
		if (!faction || group.GetFaction() != faction) return false;
		coordinator = m_VehicleCoordinator;
		return true;
	}

	AICF_FIAPatrol ReportFIAPatrolFailedMovement(SCR_AIGroup group, AIWaypoint waypoint, IEntity vehicle = null)
	{
		if (!Replication.IsServer() || !m_bStarted || !m_bRosterReady || !m_FIAPatrols)
			return null;
		return m_FIAPatrols.ReportFailedMovement(group, waypoint, vehicle);
	}

	protected AICF_AICommander GetAICommanderForFaction(
		SCR_CampaignFaction faction)
	{
		if (!faction)
			return null;
		if (faction == m_USFaction)
			return m_USAICommander;
		if (faction == m_USSRFaction)
			return m_USSRAICommander;
		return null;
	}

	protected bool AssignFactionStrategicOrder(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string reason,
		SCR_CampaignMilitaryBaseComponent excludedTarget = null,
		bool waypointSuspendedByVehicle = false)
	{
		AICF_AICommander aiCommander = GetAICommanderForFaction(faction);
		if (aiCommander)
		{
			return aiCommander.AssignOrder(
				slot,
				reason,
				excludedTarget,
				waypointSuspendedByVehicle);
		}

		return m_OrderPlanner.AssignOrder(
			slot,
			faction,
			m_ObjectiveGraph,
			m_TargetSelector,
			reason,
			excludedTarget,
			waypointSuspendedByVehicle);
	}

	protected bool ReconcileFactionStrategicOrder(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string reason,
		bool waypointSuspendedByVehicle = false)
	{
		AICF_AICommander aiCommander = GetAICommanderForFaction(faction);
		if (aiCommander)
		{
			return aiCommander.ReconcileStrategicOrder(
				slot,
				reason,
				m_Config.GetRoleMinimumDwellMs(),
				m_Config.GetCommanderIntervalMs(),
				waypointSuspendedByVehicle);
		}

		return m_OrderPlanner.ReconcileStrategicOrder(
			slot,
			faction,
			m_ObjectiveGraph,
			m_TargetSelector,
			reason,
			m_Config.GetRoleMinimumDwellMs(),
			m_Config.GetCommanderIntervalMs(),
			waypointSuspendedByVehicle);
	}

	protected bool AssignFactionLossResponseOrder(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		SCR_CampaignMilitaryBaseComponent lostBase,
		bool waypointSuspendedByVehicle = false)
	{
		AICF_AICommander aiCommander = GetAICommanderForFaction(faction);
		if (aiCommander)
		{
			return aiCommander.AssignLossResponseOrder(
				slot,
				lostBase,
				m_Config.GetRoleMinimumDwellMs(),
				m_Config.GetCommanderIntervalMs(),
				waypointSuspendedByVehicle);
		}

		return m_OrderPlanner.AssignLossResponseOrder(
			slot,
			faction,
			m_ObjectiveGraph,
			m_TargetSelector,
			lostBase,
			m_Config.GetRoleMinimumDwellMs(),
			m_Config.GetCommanderIntervalMs(),
			waypointSuspendedByVehicle);
	}

	protected string ResolveFactionCommandAuthorityLabel(FactionKey factionKey)
	{
		if (m_CommandAuthorityPolicy &&
			m_CommandAuthorityPolicy.IsAICommanderEnabled(factionKey))
		{
			return "AI";
		}
		return "PLAYER";
	}

	// Called by the server RPC on the requesting player's own PlayerController.
	// Authority re-resolves faction, role, slot and target; the client supplies
	// only a slot index and a stock Conflict base callsign.
	bool RequestSupplyTransport(SCR_PlayerController player, int request, RplId source, RplId destination, int amount, out string reason)
	{
		if (!Replication.IsServer() || m_bStopped || !m_bRosterReady || !m_Logistics ||
			m_bReplanScheduled || m_bGraphRebuildNeeded || !player) return false;
		Faction faction = SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId());
		if (!faction || (faction != m_USFaction && faction != m_USSRFaction)) return false;
		return m_Logistics.RequestTransport(player, request, source, destination, amount, reason);
	}

	bool RequestPlayerSquadCommand(SCR_PlayerController player, int slotId, AICF_ESquadCommand command, out string reason)
	{
		reason = "MATCH_UNAVAILABLE";
		if (!Replication.IsServer() || m_bStopped || !m_Campaign || !m_Campaign.IsMaster() ||
			!m_Campaign.IsRunning() || !m_bRosterReady || m_bGraphRebuildNeeded ||
			!m_OrderPlanner || !m_InfantryRecruitment)
			return false;
		reason = "GROUP_UNAVAILABLE";
		if (!player || player.GetPlayerId() <= 0 ||
			GetGame().GetPlayerManager().GetPlayerController(player.GetPlayerId()) != player)
			return false;
		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()));
		if (!faction)
			return false;
		AICF_FactionState state = GetPlayerPointFactionState(m_ContentProfile.GetStableFactionKey(faction.GetFactionKey()));
		if (!state)
			return false;
		AICF_GroupSlot slot = state.GetSlot(slotId);
		if (!slot || !slot.IsCombatReady() || !slot.GetGroup() || slot.GetGroup().GetFaction() != faction || slot.HasPendingOrderRecovery())
			return false;
		reason = "RATE_LIMITED";
		if (!ConsumePlayerOrderRateLimit(player.GetPlayerId()))
			return false;
		if (command == AICF_ESquadCommand.RECRUIT)
		{
			reason = "VEHICLE_ACTIVE";
			if (m_VehicleCoordinator && m_VehicleCoordinator.IsControllingMovement(slot))
				return false;
			if (!m_InfantryRecruitment.RequestPlayerRecruitment(slot, faction, reason))
				return false;
		}
		else if (command == AICF_ESquadCommand.RETURN_TO_AI)
		{
			AICF_AICommander commander = GetAICommanderForFaction(faction);
			reason = "AI_COMMANDER_DISABLED";
			if (!commander || !commander.OwnsSlot(slot))
				return false;
			reason = "RECRUITMENT_CLEANUP_PENDING";
			if (!m_InfantryRecruitment.CancelForSlot(slot))
				return false;
			bool suspended = m_VehicleCoordinator && m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
			m_OrderPlanner.ReleasePlayerCommand(slot);
			// Снимаем старый episode/hold до проверки guards нового AI приказа.
			ProcessRouteRecoveryEpisode(slot, faction, false);
			bool assigned = commander.AssignOrder(slot, "PLAYER_RELEASE", null, suspended);
			if (m_VehicleCoordinator && m_VehicleCoordinator.IsControllingMovement(slot))
				m_VehicleCoordinator.AdoptCurrentStrategicAssignment(slot, faction, "PLAYER_RELEASE", m_iStrategicBaseRevision);
			reason = "AI_COMMANDER_RESTORED";
			if (!assigned)
				reason = "AI_COMMANDER_PENDING_TARGET";
		}
		else
		{
			reason = "INVALID_COMMAND";
			return false;
		}
		SyncStrategicUIState();
		return true;
	}

	bool RequestPlayerOrder(int playerId, int slotId, int targetCallsign)
	{
		if (!Replication.IsServer() || m_bStopped || !m_Campaign ||
			!m_Campaign.IsRunning() || !m_OrderPlanner)
			return false;

		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(
			SCR_FactionManager.SGetPlayerFaction(playerId));
		if (!faction)
			return false;

		AICF_FactionState factionState;
		FactionKey stableFactionKey = m_ContentProfile.GetStableFactionKey(faction.GetFactionKey());
		if (stableFactionKey == "US")
			factionState = m_USState;
		else if (stableFactionKey == "USSR")
			factionState = m_USSRState;
		if (!factionState)
			return false;

		AICF_GroupSlot slot = factionState.GetSlot(slotId);
		if (!ConsumePlayerOrderRateLimit(playerId))
		{
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 target=%4 target_kind=BASE reason=RATE_LIMITED decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					faction.GetFactionKey(),
					slotId,
					targetCallsign));
			return false;
		}

		SCR_CampaignMilitaryBaseComponent target;
		SCR_CampaignMilitaryBaseManager baseManager = m_Campaign.GetBaseManager();
		if (baseManager)
			target = baseManager.FindBaseByCallsign(targetCallsign);
		if (!slot || !slot.IsCombatReady() || !target || slot.HasPendingOrderRecovery())
		{
			string rejected = string.Format(
				"player=%1 faction=%2 slot=%3 target=%4 target_kind=BASE reason=GROUP_OR_TARGET_UNAVAILABLE decision_authority=PLAYER_COMMAND authority=SERVER",
				playerId,
				faction.GetFactionKey(),
				slotId,
				targetCallsign);
			if (slot)
			{
				rejected += string.Format(
					" stable_slot=%1 numeric_slot=%2 group_generation=%3 assignment_revision=%4 intent_revision=%5",
					slot.GetStableSlotKey(),
					slot.GetSlotId(),
					slot.GetSpawnGeneration(),
					slot.GetStrategicAssignmentRevision(),
					slot.GetStrategicIntentRevision());
			}
			AICF_Stage4Diagnostics.Warning("PLAYER_ORDER_REJECTED", rejected);
			return false;
		}

		SCR_CampaignMilitaryBaseComponent oldTarget = slot.GetTargetBase();
		bool waypointSuspendedByVehicle = m_VehicleCoordinator &&
			m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
		if (!m_OrderPlanner.AssignPlayerOrder(
			slot,
			faction,
			target,
			waypointSuspendedByVehicle))
		{
			string rejected = string.Format(
				"player=%1 faction=%2 slot=%3 target=%4 target_kind=BASE reason=ROLE_OR_TARGET_INVALID decision_authority=PLAYER_COMMAND authority=SERVER",
				playerId,
				faction.GetFactionKey(),
				slotId,
				targetCallsign);
			rejected += string.Format(
				" stable_slot=%1 numeric_slot=%2 group_generation=%3 assignment_revision=%4 intent_revision=%5",
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				slot.GetStrategicIntentRevision());
			AICF_Stage4Diagnostics.Warning("PLAYER_ORDER_REJECTED", rejected);
			return false;
		}

		bool vehicleAdopted = true;
		if (m_VehicleCoordinator && m_VehicleCoordinator.IsControllingMovement(slot))
		{
			vehicleAdopted = m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
				slot,
				faction,
				"PLAYER_COMMAND",
				m_iStrategicBaseRevision);
		}

		string accepted = string.Format(
				"player=%1 faction=%2 slot=%3 slot_key=%4 role=%5 old_target=%6 target=%7 vehicle_adopted=%8",
				playerId,
				faction.GetFactionKey(),
				slotId,
				slot.GetSlotKey(),
				AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
				AICF_Stage1Diagnostics.BaseKey(oldTarget),
				AICF_Stage1Diagnostics.BaseKey(target),
				vehicleAdopted);
		accepted += string.Format(
			" target_kind=BASE stable_slot=%1 numeric_slot=%2 group_generation=%3 assignment_revision=%4 intent_revision=%5 decision_authority=PLAYER_COMMAND authority=SERVER",
			slot.GetStableSlotKey(),
			slot.GetSlotId(),
			slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(),
			slot.GetStrategicIntentRevision());
		AICF_Stage4Diagnostics.Info("PLAYER_ORDER_ACCEPTED", accepted);
		SyncStrategicUIState();
		return true;
	}

	// The RPC carries only an owned slot index and an untrusted X/Z intent.
	// Terrain height, world bounds, navmesh reachability and the durable endpoint
	// are resolved again on the authoritative server.
	bool RequestPlayerPointOrder(
		SCR_PlayerController requester,
		int playerId,
		int slotId,
		vector clientPosition,
		out string rejectionReason,
		out vector resolvedPosition,
		out bool responseDeferred)
	{
		rejectionReason = string.Empty;
		resolvedPosition = vector.Zero;
		responseDeferred = false;
		if (!Replication.IsServer() || m_bStopped || !m_Campaign ||
			!m_Campaign.IsRunning() || !m_OrderPlanner)
		{
			rejectionReason = "MATCH_UNAVAILABLE";
			if (Replication.IsServer())
			{
				AICF_Stage4Diagnostics.Warning(
					"PLAYER_ORDER_REJECTED",
					string.Format(
						"player=%1 slot=%2 target_kind=POSITION reason=MATCH_UNAVAILABLE decision_authority=PLAYER_COMMAND authority=SERVER",
						playerId,
						slotId));
			}
			return false;
		}
		if (!requester || requester.GetPlayerId() != playerId)
		{
			rejectionReason = "REQUESTER_IDENTITY_INVALID";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 slot=%2 target_kind=POSITION reason=REQUESTER_IDENTITY_INVALID decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					slotId));
			return false;
		}

		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(
			SCR_FactionManager.SGetPlayerFaction(playerId));
		if (!faction)
		{
			rejectionReason = "PLAYER_FACTION_UNAVAILABLE";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 slot=%2 target_kind=POSITION reason=PLAYER_FACTION_UNAVAILABLE decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					slotId));
			return false;
		}
		AICF_FactionState factionState;
		FactionKey stableFactionKey = m_ContentProfile.GetStableFactionKey(
			faction.GetFactionKey());
		if (stableFactionKey == "US")
			factionState = m_USState;
		else if (stableFactionKey == "USSR")
			factionState = m_USSRState;
		if (!factionState)
		{
			rejectionReason = "FACTION_NOT_MANAGED";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 target_kind=POSITION reason=FACTION_NOT_MANAGED decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					faction.GetFactionKey(),
					slotId));
			return false;
		}
		if (!ConsumePlayerOrderRateLimit(playerId))
		{
			rejectionReason = "RATE_LIMITED";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 target_kind=POSITION reason=RATE_LIMITED decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					faction.GetFactionKey(),
					slotId));
			return false;
		}

		AICF_GroupSlot slot = factionState.GetSlot(slotId);
		if (!slot || !slot.IsCombatReady() || slot.HasPendingOrderRecovery())
		{
			rejectionReason = "GROUP_UNAVAILABLE";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 target_kind=POSITION reason=GROUP_UNAVAILABLE decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					faction.GetFactionKey(),
					slotId));
			return false;
		}
		if (FindPendingPlayerPointOrder(playerId) >= 0)
		{
			rejectionReason = "REQUEST_ALREADY_PENDING";
			AICF_Stage4Diagnostics.Warning(
				"PLAYER_ORDER_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 target_kind=POSITION reason=REQUEST_ALREADY_PENDING decision_authority=PLAYER_COMMAND authority=SERVER",
					playerId,
					faction.GetFactionKey(),
					slotId));
			return false;
		}

		m_iPlayerPointRequestSequence++;
		AICF_PlayerPointOrderRequest request = new AICF_PlayerPointOrderRequest(
			requester,
			slot.GetGroup(),
			playerId,
			slotId,
			slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(),
			slot.GetStrategicIntentRevision(),
			m_iPlayerPointRequestSequence,
			stableFactionKey,
			clientPosition);
		bool waitingForNavmesh;
		bool accepted = TryCompletePlayerPointOrder(
			request,
			rejectionReason,
			resolvedPosition,
			waitingForNavmesh);
		if (!waitingForNavmesh)
			return accepted;

		m_aPendingPlayerPointOrders.Insert(request);
		responseDeferred = true;
		AICF_Stage4Diagnostics.Info(
			"PLAYER_POINT_ORDER_PENDING",
			string.Format(
				"player=%1 faction=%2 slot=%3 request_token=%4 requested_x=%5 requested_z=%6 reason=NAVMESH_TILE_LOADING authority=SERVER",
				playerId,
				stableFactionKey,
				slotId,
				request.GetRequestToken(),
				clientPosition[0],
				clientPosition[2]));
		SchedulePendingPlayerPointOrders();
		return false;
	}

	protected bool TryCompletePlayerPointOrder(
		AICF_PlayerPointOrderRequest request,
		out string rejectionReason,
		out vector resolvedPosition,
		out bool waitingForNavmesh)
	{
		rejectionReason = string.Empty;
		resolvedPosition = vector.Zero;
		waitingForNavmesh = false;
		AICF_GroupSlot slot;
		SCR_CampaignFaction faction;
		if (!Replication.IsServer() || m_bStopped || !m_Campaign ||
			!m_Campaign.IsRunning() || !m_OrderPlanner)
		{
			rejectionReason = "MATCH_UNAVAILABLE";
		}
		else if (!request || !request.GetRequester() ||
			request.GetRequester().GetPlayerId() != request.GetPlayerId())
		{
			rejectionReason = "REQUESTER_IDENTITY_CHANGED";
		}
		else
		{
			faction = SCR_CampaignFaction.Cast(
				SCR_FactionManager.SGetPlayerFaction(request.GetPlayerId()));
			if (!faction ||
				m_ContentProfile.GetStableFactionKey(faction.GetFactionKey()) !=
					request.GetStableFactionKey())
			{
				rejectionReason = "PLAYER_FACTION_CHANGED";
			}
			else
			{
				AICF_FactionState factionState = GetPlayerPointFactionState(
					request.GetStableFactionKey());
				if (factionState)
					slot = factionState.GetSlot(request.GetSlotId());
				if (!slot || slot.GetGroup() != request.GetGroup() ||
					slot.GetSpawnGeneration() != request.GetGroupGeneration() ||
					slot.GetStrategicAssignmentRevision() != request.GetAssignmentRevision() ||
					slot.GetStrategicIntentRevision() != request.GetIntentRevision())
				{
					rejectionReason = "REQUEST_IDENTITY_CHANGED";
				}
				else if (!slot.IsCombatReady() || slot.HasPendingOrderRecovery())
				{
					rejectionReason = "GROUP_UNAVAILABLE";
				}
			}
		}

		if (rejectionReason.IsEmpty() &&
			!m_OrderPlanner.TryResolvePlayerPointTarget(
				slot,
				request.GetClientPosition(),
				resolvedPosition,
				rejectionReason))
		{
			if (rejectionReason == "NAVMESH_TILE_LOADING")
			{
				rejectionReason = string.Empty;
				waitingForNavmesh = true;
				return false;
			}
		}

		if (!rejectionReason.IsEmpty())
		{
			LogPlayerPointOrderRejected(request, slot, rejectionReason);
			return false;
		}

		AICF_EOrderTargetKind oldKind = slot.GetTargetKind();
		vector oldPosition = slot.GetTargetPosition();
		bool waypointSuspendedByVehicle = m_VehicleCoordinator &&
			m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
		if (!m_OrderPlanner.AssignPlayerPointOrder(
			slot,
			faction,
			resolvedPosition,
			waypointSuspendedByVehicle))
		{
			rejectionReason = "ASSIGNMENT_FAILED";
			LogPlayerPointOrderRejected(request, slot, rejectionReason);
			return false;
		}

		bool vehicleAdopted = true;
		if (m_VehicleCoordinator && m_VehicleCoordinator.IsControllingMovement(slot))
		{
			vehicleAdopted = m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
				slot,
				faction,
				"PLAYER_POINT_COMMAND",
				m_iStrategicBaseRevision);
		}
		string accepted = string.Format(
			"player=%1 faction=%2 slot=%3 stable_slot=%4 numeric_slot=%5 target=MAP_POINT target_kind=POSITION target_x=%6 target_y=%7 target_z=%8",
			request.GetPlayerId(),
			faction.GetFactionKey(),
			request.GetSlotId(),
			slot.GetStableSlotKey(),
			slot.GetSlotId(),
			Math.Round(resolvedPosition[0]),
			Math.Round(resolvedPosition[1]),
			Math.Round(resolvedPosition[2]));
		accepted += string.Format(
			" old_target_kind=%1 old_target_x=%2 old_target_z=%3 group_generation=%4 assignment_revision=%5 intent_revision=%6 vehicle_adopted=%7 decision_authority=PLAYER_COMMAND authority=SERVER",
			AICF_OrderTargetKind.ToString(oldKind),
			Math.Round(oldPosition[0]),
			Math.Round(oldPosition[2]),
			slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(),
			slot.GetStrategicIntentRevision(),
			vehicleAdopted);
		AICF_Stage4Diagnostics.Info("PLAYER_ORDER_ACCEPTED", accepted);
		SyncStrategicUIState();
		return true;
	}

	protected AICF_FactionState GetPlayerPointFactionState(
		FactionKey stableFactionKey)
	{
		if (stableFactionKey == "US")
			return m_USState;
		if (stableFactionKey == "USSR")
			return m_USSRState;
		return null;
	}

	protected int FindPendingPlayerPointOrder(int playerId)
	{
		for (int requestIndex = 0; requestIndex < m_aPendingPlayerPointOrders.Count(); requestIndex++)
		{
			AICF_PlayerPointOrderRequest request =
				m_aPendingPlayerPointOrders[requestIndex];
			if (request && request.GetPlayerId() == playerId)
				return requestIndex;
		}
		return -1;
	}

	protected void SchedulePendingPlayerPointOrders()
	{
		if (m_bStopped || m_bPlayerPointRetryScheduled ||
			m_aPendingPlayerPointOrders.IsEmpty())
		{
			return;
		}
		m_bPlayerPointRetryScheduled = true;
		GetGame().GetCallqueue().CallLater(
			ProcessPendingPlayerPointOrders,
			PLAYER_POINT_NAVMESH_RETRY_MS,
			false);
	}

	protected void ProcessPendingPlayerPointOrders()
	{
		m_bPlayerPointRetryScheduled = false;
		for (int requestIndex = m_aPendingPlayerPointOrders.Count() - 1; requestIndex >= 0; requestIndex--)
		{
			AICF_PlayerPointOrderRequest request =
				m_aPendingPlayerPointOrders[requestIndex];
			string rejectionReason;
			vector resolvedPosition;
			bool accepted = false;
			bool waitingForNavmesh;
			if (!request)
			{
				m_aPendingPlayerPointOrders.Remove(requestIndex);
				continue;
			}
			if (System.GetTickCount(request.GetStartedAtMs()) >=
				PLAYER_POINT_NAVMESH_TIMEOUT_MS)
			{
				rejectionReason = "NAVMESH_TILE_TIMEOUT";
				AICF_GroupSlot slot;
				AICF_FactionState factionState = GetPlayerPointFactionState(
					request.GetStableFactionKey());
				if (factionState)
					slot = factionState.GetSlot(request.GetSlotId());
				LogPlayerPointOrderRejected(request, slot, rejectionReason);
			}
			else
			{
				accepted = TryCompletePlayerPointOrder(
					request,
					rejectionReason,
					resolvedPosition,
					waitingForNavmesh);
				if (waitingForNavmesh)
					continue;
			}

			SCR_PlayerController requester = request.GetRequester();
			if (requester)
			{
				requester.AICF_SendStrategicPointOrderResult(
					request.GetSlotId(),
					request.GetClientPosition(),
					accepted,
					rejectionReason,
					resolvedPosition);
			}
			m_aPendingPlayerPointOrders.Remove(requestIndex);
		}
		SchedulePendingPlayerPointOrders();
	}

	protected void CancelPendingPlayerPointOrders(string rejectionReason)
	{
		foreach (AICF_PlayerPointOrderRequest request : m_aPendingPlayerPointOrders)
		{
			if (!request || !request.GetRequester())
				continue;
			request.GetRequester().AICF_SendStrategicPointOrderResult(
				request.GetSlotId(),
				request.GetClientPosition(),
				false,
				rejectionReason,
				vector.Zero);
		}
		m_aPendingPlayerPointOrders.Clear();
	}

	protected void LogPlayerPointOrderRejected(
		AICF_PlayerPointOrderRequest request,
		AICF_GroupSlot slot,
		string rejectionReason)
	{
		if (!request)
			return;
		vector clientPosition = request.GetClientPosition();
		string rejected = string.Format(
			"player=%1 faction=%2 slot=%3 target_kind=POSITION requested_x=%4 requested_z=%5 reason=%6 request_token=%7 authority=SERVER",
			request.GetPlayerId(),
			request.GetStableFactionKey(),
			request.GetSlotId(),
			clientPosition[0],
			clientPosition[2],
			rejectionReason,
			request.GetRequestToken());
		if (slot)
		{
			rejected += string.Format(
				" stable_slot=%1 numeric_slot=%2 group_generation=%3 assignment_revision=%4 intent_revision=%5 decision_authority=PLAYER_COMMAND",
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				slot.GetStrategicIntentRevision());
		}
		AICF_Stage4Diagnostics.Warning("PLAYER_ORDER_REJECTED", rejected);
	}

	protected bool ConsumePlayerOrderRateLimit(int playerId)
	{
		int nowMs = System.GetTickCount();
		int playerOrderIndex = m_aPlayerOrderIds.Find(playerId);
		if (playerOrderIndex >= 0)
		{
			if (System.GetTickCount(m_aPlayerOrderAtMs[playerOrderIndex]) <
				PLAYER_ORDER_RATE_LIMIT_MS)
			{
				return false;
			}
			m_aPlayerOrderAtMs[playerOrderIndex] = nowMs;
			return true;
		}
		m_aPlayerOrderIds.Insert(playerId);
		m_aPlayerOrderAtMs.Insert(nowMs);
		return true;
	}

	// Applies commander-owned group doctrine while retaining authoritative
	// faction, slot and bounds validation. Role/mobility affect the live group;
	// desired size is used by the next initial/replacement roster construction.
	bool RequestPlayerGroupConfiguration(
		int playerId,
		int slotId,
		int roleCode,
		int unitTypeCode,
		int desiredSize)
	{
		if (!Replication.IsServer() || m_bStopped || !m_Campaign ||
			!m_Campaign.IsRunning() || !m_OrderPlanner)
		{
			return false;
		}

		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(
			SCR_FactionManager.SGetPlayerFaction(playerId));
		if (!faction)
			return false;

		AICF_FactionState factionState;
		FactionKey stableFactionKey = m_ContentProfile.GetStableFactionKey(faction.GetFactionKey());
		if (stableFactionKey == "US")
			factionState = m_USState;
		else if (stableFactionKey == "USSR")
			factionState = m_USSRState;
		if (!factionState)
			return false;

		int nowMs = System.GetTickCount();
		int playerConfigIndex = m_aPlayerConfigIds.Find(playerId);
		if (playerConfigIndex >= 0)
		{
			if (System.GetTickCount(m_aPlayerConfigAtMs[playerConfigIndex]) <
				PLAYER_CONFIG_RATE_LIMIT_MS)
			{
				return false;
			}
			m_aPlayerConfigAtMs[playerConfigIndex] = nowMs;
		}
		else
		{
			m_aPlayerConfigIds.Insert(playerId);
			m_aPlayerConfigAtMs.Insert(nowMs);
		}

		AICF_GroupSlot slot = factionState.GetSlot(slotId);
		if (!slot || roleCode < AICF_EGroupRole.ATTACK ||
			roleCode > AICF_EGroupRole.RESERVE ||
			unitTypeCode < AICF_EGroupUnitType.INFANTRY ||
			unitTypeCode > AICF_EGroupUnitType.MOTORIZED_ARMED_LIGHT ||
			desiredSize < AICF_Stage1Config.MIN_GROUP_SIZE ||
			desiredSize > AICF_Stage1Config.MAX_GROUP_SIZE ||
			(unitTypeCode == AICF_EGroupUnitType.MOTORIZED_ARMED_LIGHT &&
				(desiredSize < 2 || desiredSize > 4)))
		{
			AICF_Stage4Diagnostics.Warning(
				"GROUP_CONFIG_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 role=%4 type=%5 size=%6 reason=INVALID_BOUNDS",
					playerId,
					faction.GetFactionKey(),
					slotId,
					roleCode,
					unitTypeCode,
					desiredSize));
			return false;
		}

		AICF_EGroupRole oldRole = slot.GetRole();
		AICF_EGroupUnitType oldUnitType = slot.GetUnitType();
		int oldDesiredSize = slot.GetDesiredSize();
		if ((oldDesiredSize != desiredSize || oldUnitType != unitTypeCode) &&
			slot.GetState() == AICF_EGroupSlotState.SPAWNING)
		{
			AICF_Stage4Diagnostics.Warning(
				"GROUP_CONFIG_REJECTED",
				string.Format(
					"player=%1 faction=%2 slot=%3 old_size=%4 size=%5 reason=ROSTER_SPAWN_ACTIVE",
					playerId,
					faction.GetFactionKey(),
					slotId,
					oldDesiredSize,
					desiredSize));
			return false;
		}
		if (oldRole == roleCode && oldUnitType == unitTypeCode &&
			oldDesiredSize == desiredSize)
		{
			return true;
		}
		if (oldRole != roleCode && slot.HasPendingOrderRecovery())
		{
			// ClearOrder replaces the objective and would otherwise erase a live
			// reliability attempt without assigning a terminal accounting outcome.
			SupersedePendingOrderRecovery(
				slot,
				faction,
				"PLAYER_ROLE_CHANGE");
		}

		if (!factionState.ApplyCommanderConfiguration(
			slotId,
			roleCode,
			unitTypeCode,
			desiredSize))
		{
			return false;
		}

		bool roleChanged = oldRole != slot.GetRole();
		bool unitTypeChanged = oldUnitType != slot.GetUnitType();
		bool vehicleControlled = m_VehicleCoordinator &&
			m_VehicleCoordinator.IsControllingMovement(slot);
		bool vehicleRestorePending = m_VehicleCoordinator &&
			m_VehicleCoordinator.IsRestorePending(slot);
		bool waypointSuspendedByVehicle = m_VehicleCoordinator &&
			m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
		bool orderAssigned = true;
		if (roleChanged && slot.IsCombatReady())
		{
			if (!waypointSuspendedByVehicle)
				m_OrderPlanner.ClearOrder(slot);
			else if (slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
			{
				// POSITION posture is intentionally role-independent, so a suspended
				// assignment would otherwise look unchanged. Advance runtime identity
				// before vehicle adoption so callbacks carrying the former role cannot
				// commit after this configuration change.
				slot.TouchCommanderConfiguration();
			}
			orderAssigned = AssignFactionStrategicOrder(
				slot,
				faction,
				"PLAYER_ROLE_CHANGE",
				null,
				waypointSuspendedByVehicle);
			// A unit profile change invalidates the admitted vehicle assignment. Let
			// VehicleCoordinator observe the old/new mismatch and terminate it instead
			// of retarget-committing a snapshot with a different vehicle doctrine.
			if (orderAssigned && vehicleControlled && !vehicleRestorePending &&
				!unitTypeChanged)
			{
				m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
					slot,
					faction,
					"PLAYER_ROLE_CHANGE",
					m_iStrategicBaseRevision);
			}
		}
		else if (unitTypeChanged && slot.IsCombatReady())
		{
			slot.TouchCommanderConfiguration();
		}
		bool explicitVehicleAdmissionRequested = false;
		if (unitTypeChanged && slot.GetUnitType() != AICF_EGroupUnitType.INFANTRY &&
			m_VehicleCoordinator)
		{
			explicitVehicleAdmissionRequested =
				m_VehicleCoordinator.RequestExplicitVehicleAdmission(
					slot,
					faction,
					"PLAYER_UNIT_TYPE_CHANGED");
		}

		string configDetails = string.Format(
			"player=%1 faction=%2 slot=%3 slot_key=%4 old_role=%5 role=%6 old_type=%7 type=%8",
			playerId,
			faction.GetFactionKey(),
			slotId,
			slot.GetSlotKey(),
			oldRole,
			slot.GetRole(),
			oldUnitType,
			slot.GetUnitType());
		configDetails += string.Format(
			" old_size=%1 size=%2 order_assigned=%3 size_apply=NEXT_DEPLOYMENT explicit_vehicle_admission=%4",
			oldDesiredSize,
			slot.GetDesiredSize(),
			orderAssigned,
			explicitVehicleAdmissionRequested);
		AICF_Stage4Diagnostics.Info("GROUP_CONFIG_ACCEPTED", configDetails);
		if (unitTypeChanged)
		{
			// TYPE_CHANGED records desired state only. Site planning and every
			// physical vehicle side effect belong to the vehicle-domain ticks.
			AICF_Stage4Diagnostics.Info(
				"VEHICLE_TYPE_CHANGED",
				configDetails + " flow=TYPE_CHANGED desired_only=1 cap_reserved=0 entity_created=0");
		}
		SyncStrategicUIState();
		return true;
	}

	protected bool SpawnInitialRoster(AICF_FactionState factionState, SCR_CampaignFaction faction)
	{
		if (m_bStopped || s_ActiveController != this) return true;
		if (!factionState || !faction)
			return false;
		if (factionState.GetExpectedSlotCount() == 0)
			return factionState.GetSlotCount() == 0;

		// During the first frames Conflict has initialized HQs but still reports all spawn points
		// inactive. Initial deployment is free and may use its owned, uncontested HQ directly;
		// replacements later use the stricter live spawn-point validation.
		SCR_CampaignMilitaryBaseComponent spawnBase = faction.GetMainBase();
		if (!spawnBase || !spawnBase.GetOwner() || !spawnBase.IsInitialized() ||
			spawnBase.GetFaction() != faction ||
			spawnBase.GetCaptureState() != SCR_EBaseCaptureState.NONE ||
			spawnBase.IsBeingCaptured())
		{
			AICF_Stage1Diagnostics.Error(
				"INITIAL_SPAWN_SITE_MISSING",
				string.Format("faction=%1", faction.GetFactionKey()));
			return false;
		}

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot || !slot.BeginInitialSpawn())
				return false;

			AICF_Stage2Diagnostics.Info(
				"SPAWN_ATTEMPT_STARTED",
				string.Format(
					"faction=%1 slot=%2 generation=%3 kind=INITIAL",
					faction.GetFactionKey(),
					slotId,
					slot.GetSpawnGeneration()));

			AICF_Stage1Diagnostics.Info(
				"ROLE_ASSIGNED",
				string.Format(
					"faction=%1 slot=%2 slot_key=%3 role=%4",
					faction.GetFactionKey(),
					slotId,
					slot.GetSlotKey(),
					AICF_Stage1Diagnostics.RoleToString(slot.GetRole())));

			SCR_AIGroup group = m_GroupSpawner.SpawnGroup(
				faction,
				spawnBase,
				slotId,
				slot.GetDeploymentSize());
			int initialGeneration = slot.GetSpawnGeneration();
			if (!group || !BindManagedGroup(factionState, faction, slot, group, "INITIAL"))
			{
				if (group)
					RplComponent.DeleteRplEntity(group, false);
				slot.ResetInitialSpawn();
				return false;
			}

			if (!IsCurrentRosterSpawnOwner(factionState, slot, group, initialGeneration)) return true;
			group.GetOnEmpty().Insert(OnGroupEmpty);
		}

		return true;
	}

	protected void Update()
	{
		if (m_bStopped)
			return;
		if (GetGame())
		{
			AICF_AIWorldQuotaService quota = AICF_AIWorldQuotaService.GetAuthorityForWorld(GetGame().GetWorld());
			if (quota) quota.Maintain();
		}

		if (!m_Campaign)
		{
			Fail("CAMPAIGN_LOST", "SCR_GameModeCampaign is no longer available");
			return;
		}

		if (!m_Campaign.IsRunning())
		{
			// On dedicated startup HasStarted() becomes true several frames before RUNNING.
			if (m_bCampaignWasRunning)
			{
				if (m_VictorySystem && m_VictorySystem.IsEnded())
				{
					if (m_VictorySystem.ConfirmMatchEnd(m_Campaign))
						FinalizeResult();
				}
				else
				{
					AICF_Stage1Diagnostics.Result(false, "reason=STOCK_MATCH_ENDED_BEFORE_AICF_VICTORY");
					m_bResultLogged = true;
					Stop(false);
				}
			}
			return;
		}
		m_bCampaignWasRunning = true;

		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			m_EconomySystem.UpdateLogistics(m_USFaction, m_USSRFaction);
		ProcessFaction(m_USState, m_USFaction);
		ProcessFaction(m_USSRState, m_USSRFaction);
		if (m_bRosterReady && m_InfantryRecruitment)
		{
			m_InfantryRecruitment.Update(m_USState, m_USFaction, m_USSRState, m_USSRFaction,
				m_Config.GetMaxManagedAgents() - CountProjectedManagedAgentsForSpawn(null),
				!m_bReplanScheduled && !m_bGraphRebuildNeeded);
		}
		if (m_bRosterReady && m_EquipmentService)
			m_EquipmentService.Update(m_USState, m_USFaction, m_USSRState, m_USSRFaction, m_VehicleCoordinator,
				!m_bReplanScheduled && !m_bGraphRebuildNeeded);
		// The facade always advances independent asset cleanup. During the delayed
		// graph-rebuild window it suppresses Trip dispatch only, so no stale target
		// is admitted while protected-clearance and delete confirmation keep moving.
		if (m_VehicleCoordinator)
		{
			m_VehicleCoordinator.Update(
				m_USState,
				m_USFaction,
				m_USSRState,
				m_USSRFaction,
				m_iStrategicBaseRevision,
				!m_bReplanScheduled && !m_bGraphRebuildNeeded);
		}
		// Sample continuous MOB presence at the one-second authority cadence. If it
		// were sampled only on CommanderTick, a group entering just after a tick could
		// remain for almost three commander intervals before the two-interval error.
		AuditActiveFactionTasking(m_USState, m_USFaction);
		AuditActiveFactionTasking(m_USSRState, m_USSRFaction);
		if (m_GroupMapMarkers)
			m_GroupMapMarkers.Sync(m_USState, m_USSRState, m_VehicleCoordinator);
		TryLogInitialSpawnQueueSettled();
		TryLogRosterReady();
		if (m_ManagedObservers)
			m_ManagedObservers.Update(m_USState, m_USSRState);
		if ((m_bRosterReady || m_bInitialSpawnQueueSettled) && m_Construction)
			m_Construction.Update();
		if ((m_bRosterReady || m_bInitialSpawnQueueSettled) && m_BaseBuilders)
			m_BaseBuilders.Update();
		if (m_bRosterReady && m_FIAGarrisons)
			m_FIAGarrisons.Update();
		if (m_bRosterReady && m_FIAPatrols)
			m_FIAPatrols.Update(!m_bReplanScheduled && !m_bGraphRebuildNeeded);
		if (m_bRosterReady && m_Logistics)
			m_Logistics.Update(m_USFaction, m_USSRFaction, !m_bReplanScheduled && !m_bGraphRebuildNeeded);
		SyncStage4State();
		SyncStrategicUIState();
		EvaluateVictory();
		if (m_Loadouts)
			m_Loadouts.Update();
		if (m_VehiclePresets)
			m_VehiclePresets.Update();
		if (m_VehicleCrewReturn) m_VehicleCrewReturn.Update();
	}

	protected void ProcessFaction(AICF_FactionState factionState, SCR_CampaignFaction faction)
	{
		if (!factionState || !faction)
			return;

		int nowMs = System.GetTickCount();
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;

			if (slot.GetState() == AICF_EGroupSlotState.SPAWNING)
			{
				SCR_AIGroup spawningGroup = slot.GetGroup();
				int expectedSize = slot.GetDeploymentSize();
				int actualCount;
				if (spawningGroup)
				{
					array<AIAgent> observedAgents = {};
					spawningGroup.GetAgents(observedAgents);
					actualCount = observedAgents.Count();
					foreach (AIAgent observedAgent : observedAgents)
						slot.ObserveRosterAgent(observedAgent);
				}
				MaybeLogSpawnAudit(faction, slot, false);
				if (spawningGroup && actualCount > expectedSize)
				{
					int factionMismatchCount;
					int nonAliveCount;
					AICF_GroupRuntime.HasExactFactionRoster(
						spawningGroup,
						faction.GetFactionKey(),
						expectedSize,
						actualCount,
						factionMismatchCount,
						nonAliveCount);
					HandleInvalidRoster(
						factionState,
						faction,
						slot,
						actualCount,
						factionMismatchCount,
						nonAliveCount);
				}
				else if (spawningGroup && slot.IsRosterSpawnRequested() &&
					actualCount == expectedSize &&
					spawningGroup.GetNumberOfMembersToSpawn() == expectedSize)
				{
					int factionMismatchCount;
					int nonAliveCount;
					bool rosterValid = AICF_GroupRuntime.HasExactFactionRoster(
						spawningGroup,
						faction.GetFactionKey(),
						expectedSize,
						actualCount,
						factionMismatchCount,
						nonAliveCount);
					if (rosterValid && !slot.ApplyDeploymentLoadouts(faction))
					{
						HandleSpawnTimeout(factionState, faction, slot);
						continue;
					}
					if (rosterValid && slot.MarkReady())
						CompleteReadyDeployment(factionState, faction, slot);
					else if (!rosterValid)
						HandleInvalidRoster(
							factionState,
							faction,
							slot,
							actualCount,
							factionMismatchCount,
							nonAliveCount);
				}
				else if (slot.GetSpawnSimulationAgeMs() >= GROUP_SPAWN_TIMEOUT_MS)
					HandleSpawnTimeout(factionState, faction, slot);
				continue;
			}

			if (slot.GetState() == AICF_EGroupSlotState.READY && !slot.GetGroup())
			{
				HandleLostReadyGroup(factionState, faction, slot);
				continue;
			}
			slot.UpdateReplacementOrigin();

			if (slot.GetState() == AICF_EGroupSlotState.WAITING &&
				m_EconomySystem && m_EconomySystem.IsEnabled())
			{
				m_EconomySystem.AdvanceRequest(faction, slot);
				if (!m_bReplanScheduled && !m_bGraphRebuildNeeded &&
					m_EconomySystem.IsRequestAttemptDue(faction, slot, nowMs) &&
					slot.IsReinforcementDue(nowMs))
					TryStartReplacement(factionState, faction, slot, nowMs);
			}
			else if (slot.IsReinforcementDue(nowMs))
			{
				TryStartReplacement(factionState, faction, slot, nowMs);
			}
		}
	}

	protected void CompleteReadyDeployment(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot)
	{
		if (!slot || !slot.IsCombatReady())
			return;
		bool replacement = slot.IsReplacementDeployment();

		DetachSpawnObservers(slot.GetGroup());
		slot.RecordDeploymentMembers();

		int managedAgents;
		int recoveredFromMaxLOD;
		if (!m_ManagedAILODPolicy.KeepCaptureEligible(slot.GetGroup(), managedAgents, recoveredFromMaxLOD))
		{
			AICF_Stage1Diagnostics.Error(
				"MANAGED_AI_LOD_POLICY_FAILED",
				string.Format("faction=%1 slot=%2", faction.GetFactionKey(), slot.GetSlotId()));
			if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
				RejectReadyReplacement(factionState, faction, slot, "MANAGED_AI_LOD_POLICY_FAILED");
			return;
		}

		string reason = "INITIAL_DEPLOYMENT";
		AICF_EDeploymentKind deploymentKind = AICF_EDeploymentKind.INITIAL;
		if (replacement)
		{
			reason = "REPLACEMENT_DEPLOYMENT";
			deploymentKind = AICF_EDeploymentKind.REPLACEMENT;
		}

		if (!slot.GetWaypoint() &&
			!AssignFactionStrategicOrder(slot, faction, reason))
		{
			if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
				RejectReadyReplacement(factionState, faction, slot, "ORDER_ASSIGNMENT_FAILED");
			return;
		}

		bool cohesionApplied = m_GroupCohesionPolicy.Apply(slot.GetGroup());
		int combatConfiguredAgents = AICF_ManagedAICombatPolicy.Apply(slot.GetGroup());
		string combatPolicyDetails = string.Format(
			"faction=%1 slot=%2 generation=%3 deployment=%4 skill=EXPERT configured_agents=%5 expected_agents=%6",
			faction.GetFactionKey(),
			slot.GetSlotId(),
			slot.GetSpawnGeneration(),
			reason,
			combatConfiguredAgents,
			slot.GetDeploymentSize());
		if (combatConfiguredAgents == slot.GetDeploymentSize())
			AICF_Stage35Diagnostics.Info("GROUP_COMBAT_POLICY_APPLIED", combatPolicyDetails);
		else
			AICF_Stage35Diagnostics.Error("GROUP_COMBAT_POLICY_INCOMPLETE", combatPolicyDetails);

		AICF_Stage2Diagnostics.Info(
			"GROUP_COHESION_POLICY_APPLIED",
			string.Format(
				"faction=%1 slot=%2 formation=%3 displacement=0 success=%4",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				AICF_GroupCohesionPolicy.FORMATION_NAME,
				cohesionApplied));

		int ticketsBefore = factionState.GetTickets();
		if (!slot.CanCommitDeploymentReady())
		{
			AICF_Stage1Diagnostics.Error(
				"SLOT_COMMIT_PRECONDITION_FAILED",
				string.Format("faction=%1 slot=%2", faction.GetFactionKey(), slot.GetSlotId()));
			if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
				RejectReadyReplacement(factionState, faction, slot, "SLOT_COMMIT_PRECONDITION_FAILED");
			return;
		}

		bool deploymentCommitted;
		if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
			deploymentCommitted = m_EconomySystem.TryCommitDeployment(factionState, faction, slot);
		else
			deploymentCommitted = factionState.TryCommitDeployment(deploymentKind);
		if (!deploymentCommitted)
		{
			AICF_Stage1Diagnostics.Error(
				"TICKET_COMMIT_FAILED",
				string.Format("faction=%1 slot=%2 tickets=%3", faction.GetFactionKey(), slot.GetSlotId(), ticketsBefore));
			if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
				RejectReadyReplacement(factionState, faction, slot, "DEPLOYMENT_COMMIT_FAILED");
			return;
		}

		if (!slot.CommitDeploymentReady())
		{
			AICF_Stage1Diagnostics.Error(
				"SLOT_COMMIT_FAILED",
				string.Format("faction=%1 slot=%2", faction.GetFactionKey(), slot.GetSlotId()));
			if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
			{
				m_EconomySystem.RollbackCommittedDeployment(
					factionState,
					faction,
					slot,
					"SLOT_COMMIT_FAILED");
				RejectReadyReplacement(factionState, faction, slot, "SLOT_COMMIT_FAILED");
			}
			return;
		}
		if (replacement && m_EconomySystem && m_EconomySystem.IsEnabled())
			m_EconomySystem.FinalizeDeployment(faction, slot);

		AICF_Stage1Diagnostics.Info(
			"GROUP_SPAWNED",
			string.Format(
				"faction=%1 slot=%2 slot_key=%3 generation=%4 deployment=%5 initial_agents=%6 faction_correct=1",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				slot.GetSlotKey(),
				slot.GetSpawnGeneration(),
				reason,
				slot.GetGroup().GetAgentsCount()));
		AICF_Stage35Diagnostics.Info(
			"GROUP_ROSTER_READY",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 generation=%4 deployment=%5 initial_agents=%6 expected_agents=%7 faction_correct=1",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				reason,
				slot.GetGroup().GetAgentsCount(),
				slot.GetDeploymentSize()));

		AICF_Stage1Diagnostics.Info(
			"SLOT_READY",
			string.Format(
				"faction=%1 slot=%2 group=%3 agents=%4 deployment=%5 lod_policy=PREVENT_MAX recovered_from_max_lod=%6",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				GroupKey(slot.GetGroup()),
				slot.GetGroup().GetAgentsCount(),
				reason,
				recoveredFromMaxLOD));

		if (replacement)
		{
			m_bObservedReinforcement = true;
			m_bObservedTicketDebit = true;
			AICF_Stage1Diagnostics.Info(
				"TICKET_DEBIT",
				string.Format(
					"faction=%1 slot=%2 before=%3 after=%4 reason=REPLACEMENT_SPAWNED",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					ticketsBefore,
					factionState.GetTickets()));
			SyncTickets();
		}
	}

	protected void TryStartReplacement(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		int nowMs)
	{
		int scheduledReadyAtMs = slot.GetReinforcementReadyAtMs();
		bool economyEnabled = m_EconomySystem && m_EconomySystem.IsEnabled();
		if (CountConcurrentReplacementSpawns() >= m_Stage2Config.GetMaxConcurrentReplacementSpawns())
		{
			// This is intentional load shedding, not a reinforcement timing fault.
			// Move the due time with the queue so the eventual start is measured from
			// the slot's actual scheduled turn rather than its original contention time.
			slot.PostponeReinforcementUntil(nowMs + UPDATE_INTERVAL_MS);
			if (slot.MarkLoadBlockReported())
			{
				AICF_Stage2Diagnostics.Info(
					"LOAD_LIMIT_BLOCKED",
					string.Format(
						"faction=%1 slot=%2 reason=SPAWN_CONCURRENCY active=%3 limit=%4",
						faction.GetFactionKey(),
						slot.GetSlotId(),
						CountConcurrentReplacementSpawns(),
						m_Stage2Config.GetMaxConcurrentReplacementSpawns()));
			}
			return;
		}
		bool releasedFromLoadQueue = slot.HasLoadBlockReport();
		slot.ResetLoadBlockReported();
		if (releasedFromLoadQueue)
		{
			AICF_Stage2Diagnostics.Info(
				"LOAD_LIMIT_RELEASED",
				string.Format(
					"faction=%1 slot=%2 action=START_REPLACEMENT",
					faction.GetFactionKey(),
					slot.GetSlotId()));
		}

		// Capacity is a preflight, not a spawn attempt. Project this slot at its
		// commander-selected roster size while all other SPAWNING slots retain their
		// own desired-size reservations. Doing this before BeginReplacementSpawn()
		// prevents a genuine capacity wait from consuming group generations.
		int managedAgents = CountManagedAgents();
		int projectedManagedAgents = CountProjectedManagedAgentsForSpawn(slot);
		int managedAgentLimit = m_Config.GetMaxManagedAgents();
		if (projectedManagedAgents > managedAgentLimit)
		{
			slot.PostponeReinforcementUntil(nowMs + GetReplacementRetryMs());
			if (slot.MarkAgentLimitBlockReported())
			{
				AICF_Stage1Diagnostics.Warning(
					"REINFORCEMENT_BLOCKED",
					string.Format(
						"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 managed_agents=%5 requested_agents=%6 projected_managed_agents=%7 limit=%8 reason=AI_LIMIT generation_unchanged=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetStableSlotKey(),
						slot.GetSlotId(),
						managedAgents,
						slot.GetDeploymentSize(),
						projectedManagedAgents,
						managedAgentLimit,
						slot.GetSpawnGeneration()));
			}
			return;
		}
		if (slot.HasAgentLimitBlockReport())
		{
			slot.ResetAgentLimitBlockReported();
			AICF_Stage1Diagnostics.Info(
				"REINFORCEMENT_CAPACITY_RELEASED",
				string.Format(
					"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 managed_agents=%5 requested_agents=%6 projected_managed_agents=%7 limit=%8 action=START_REPLACEMENT",
					faction.GetFactionKey(),
					slot.GetSlotKey(),
					slot.GetStableSlotKey(),
					slot.GetSlotId(),
					managedAgents,
					slot.GetDeploymentSize(),
					projectedManagedAgents,
					managedAgentLimit));
		}

		int unmaterializedRecruits;
		if (m_InfantryRecruitment) unmaterializedRecruits = m_InfantryRecruitment.CountUnmaterializedAgents();
		AICF_SpawnAdmission nativeAdmission = AICF_SpawnAdmission.Inspect(GetGame().GetAIWorld(), m_USState, m_USSRState, slot, unmaterializedRecruits);
		if (!nativeAdmission.CanAdmit())
		{
			slot.PostponeReinforcementUntil(nowMs + UPDATE_INTERVAL_MS);
			if (slot.MarkNativeSpawnCapacityReported())
				AICF_Stage1Diagnostics.Info("GROUP_SPAWN_NATIVE_CAPACITY_WAIT",
					string.Format("faction=%1 slot=%2 stable_slot=%3 generation=%4 generation_unchanged=1 ",
						faction.GetFactionKey(), slot.GetSlotId(), slot.GetStableSlotKey(), slot.GetSpawnGeneration()) + nativeAdmission.Details());
			return;
		}
		if (slot.HasNativeSpawnCapacityReport())
		{
			slot.ResetNativeSpawnCapacityReport();
			AICF_Stage1Diagnostics.Info("GROUP_SPAWN_NATIVE_CAPACITY_RELEASED",
				string.Format("faction=%1 slot=%2 stable_slot=%3 generation=%4 generation_unchanged=1 ",
					faction.GetFactionKey(), slot.GetSlotId(), slot.GetStableSlotKey(), slot.GetSpawnGeneration()) + nativeAdmission.Details());
		}

		AICF_AIWorldQuotaService quotaAdmission = AICF_AIWorldQuotaService.GetAuthorityForWorld(GetGame().GetWorld());
		if (quotaAdmission && !quotaAdmission.ReserveReplacement(factionState, slot))
		{
			slot.PostponeReinforcementUntil(nowMs + UPDATE_INTERVAL_MS);
			if (slot.MarkQuotaSpawnCapacityReported())
				AICF_Stage1Diagnostics.Info("GROUP_SPAWN_QUOTA_WAIT", string.Format(
					"faction=%1 slot=%2 generation=%3 generation_unchanged=1 request_issued=0 debit=0 reason=%4 ",
					faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), quotaAdmission.GetLastReason()) +
					quotaAdmission.BudgetDetails(AICF_EAIQuotaBucket.COMBAT, slot.GetDeploymentSize()));
			return;
		}
		if (quotaAdmission && slot.HasQuotaSpawnCapacityReport())
		{
			slot.ResetQuotaSpawnCapacityReport();
			AICF_Stage1Diagnostics.Info("GROUP_SPAWN_QUOTA_RELEASED", string.Format(
				"faction=%1 slot=%2 generation=%3 generation_unchanged=1 ", faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration()) +
				quotaAdmission.BudgetDetails(AICF_EAIQuotaBucket.COMBAT, slot.GetDeploymentSize()));
		}

		if (!economyEnabled && !factionState.TryReserveDeployment(AICF_EDeploymentKind.REPLACEMENT))
		{
			if (quotaAdmission) quotaAdmission.CancelPlannedSlot(slot);
			return;
		}

		if (!slot.BeginReplacementSpawn(nowMs))
		{
			if (quotaAdmission) quotaAdmission.CancelPlannedSlot(slot);
			if (!economyEnabled)
				factionState.ReleaseDeploymentReservation(AICF_EDeploymentKind.REPLACEMENT);
			return;
		}

		AICF_Stage2Diagnostics.Info(
			"SPAWN_ATTEMPT_STARTED",
			string.Format(
				"faction=%1 slot=%2 generation=%3 kind=REPLACEMENT",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration()));

		int replacementOvershootMs = nowMs - scheduledReadyAtMs;
		if (!economyEnabled && (replacementOvershootMs < 0 || replacementOvershootMs > 2000))
		{
			AICF_Stage1Diagnostics.Error(
				"REINFORCEMENT_TIMING_VIOLATION",
				string.Format(
					"faction=%1 slot=%2 overshoot_ms=%3",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					replacementOvershootMs));
		}

		SCR_AIGroup group;
		SCR_CampaignMilitaryBaseComponent spawnBase;
		bool spawnSucceeded;
		if (economyEnabled)
		{
			if (m_EconomySystem.TryBeginDeployment(factionState, faction, slot, spawnBase))
			{
				string spawnValidationFailure;
				if (m_EconomySystem.ValidateReservationForSpawn(
					factionState,
					faction,
					slot,
					spawnValidationFailure))
				{
					spawnSucceeded = m_ReinforcementSystem.TrySpawnAtBase(
						faction,
						slot,
						spawnBase,
						m_ConflictAdapter,
						m_GroupSpawner,
						group);
				}
			}
			if (m_EconomySystem.HasRejectedUnsafeSite())
				m_ReinforcementSystem.MarkRejectedUnsafeSite();
		}
		else
		{
			spawnSucceeded = m_ReinforcementSystem.TrySpawn(
				m_Campaign,
				faction,
				slot,
				m_ConflictAdapter,
				m_GroupSpawner,
				group,
				spawnBase);
		}
		if (!spawnSucceeded)
		{
			AbortReplacementAttempt(factionState, faction, slot, "SPAWN_FAILED");
			slot.ReturnSpawnToWait(nowMs + GetReplacementRetryMs());
			return;
		}

		int replacementGeneration = slot.GetSpawnGeneration();
		if (!BindManagedGroup(factionState, faction, slot, group, "REPLACEMENT"))
		{
			RplComponent.DeleteRplEntity(group, false);
			AbortReplacementAttempt(factionState, faction, slot, "BIND_FAILED");
			slot.ReturnSpawnToWait(nowMs + GetReplacementRetryMs());
			return;
		}

		if (!IsCurrentRosterSpawnOwner(factionState, slot, group, replacementGeneration)) return;
		group.GetOnEmpty().Insert(OnGroupEmpty);
		AICF_Stage1Diagnostics.Info(
			"REINFORCEMENT_SPAWNED",
			string.Format(
				"faction=%1 slot=%2 group=%3 base=%4",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				GroupKey(group),
				AICF_Stage1Diagnostics.BaseKey(spawnBase)));
	}

	protected int GetReplacementRetryMs()
	{
		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			return m_EconomySystem.GetRetryIntervalMs();
		return REINFORCEMENT_RETRY_MS;
	}

	protected void AbortReplacementAttempt(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		string reason)
	{
		AICF_AIWorldQuotaService quota = AICF_AIWorldQuotaService.GetAuthorityForWorld(GetGame().GetWorld());
		if (quota) quota.CancelPlannedSlot(slot);
		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			m_EconomySystem.AbortDeployment(factionState, faction, slot, reason);
		else if (factionState)
			factionState.ReleaseDeploymentReservation(AICF_EDeploymentKind.REPLACEMENT);
	}

	protected void BeginEconomyReinforcementRequest(
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		SCR_CampaignMilitaryBaseComponent savedTargetBase)
	{
		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			m_EconomySystem.BeginRequest(faction, slot, savedTargetBase);
	}

	protected void RejectReadyReplacement(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		string reason)
	{
		if (!slot || !slot.IsReplacementDeployment())
			return;
		SCR_AIGroup group = slot.GetGroup();
		DetachSpawnObservers(group);
		m_OrderPlanner.ClearOrder(slot);
		AbortReplacementAttempt(factionState, faction, slot, reason);
		if (group)
		{
			m_ManagedAILODPolicy.Release(group);
			group.GetOnEmpty().Remove(OnGroupEmpty);
			RplComponent.DeleteRplEntity(group, false);
		}
		if (!slot.MarkDestroyed())
			return;
		slot.BeginReinforcementWait(System.GetTickCount() + GetReplacementRetryMs());
		AICF_Stage4Diagnostics.Warning(
			"READY_DEPLOYMENT_REJECTED",
			string.Format(
				"faction=%1 slot=%2 reason=%3 action=ROLLBACK_AND_RETRY",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				reason));
	}

	protected bool BindManagedGroup(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		SCR_AIGroup group,
		string deploymentKind)
	{
		if (!factionState || !faction || !slot || !group)
			return false;

		string rejectionReason;
		if (slot.GetGroup())
			rejectionReason = "SLOT_ALREADY_BOUND";
		else if (IsGroupBoundElsewhere(group, slot))
			rejectionReason = "GROUP_ALREADY_MANAGED";
		else if (!slot.BindSpawnedGroup(group))
			rejectionReason = "SLOT_STATE_REJECTED";

		if (!rejectionReason.IsEmpty())
		{
			m_iDuplicateSpawnsPrevented++;
			AICF_Stage2Diagnostics.Warning(
				"DUPLICATE_SPAWN_PREVENTED",
				string.Format(
					"faction=%1 slot=%2 generation=%3 group=%4 reason=%5",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					slot.GetSpawnGeneration(),
					GroupKey(group),
					rejectionReason));
			return false;
		}

		AICF_AIWorldQuotaService quota = AICF_AIWorldQuotaService.GetAuthorityForWorld(group.GetWorld());
		AICF_AIQuotaGroupOwner quotaOwner;
		if (quota) quotaOwner = quota.GetOwners().RegisterSlot(factionState, slot);
		if (quota && (!quotaOwner || !quota.BindPlannedGroup(quotaOwner)))
		{
			AICF_Stage1Diagnostics.Error("AI_QUOTA_SLOT_BIND_REJECTED", string.Format(
				"faction=%1 slot=%2 generation=%3", factionState.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration()));
			return false;
		}

		// Observe both queue callbacks without giving them authority to mark READY.
		// The exact alive/faction poll remains the acceptance gate.
		group.GetOnAgentAdded().Insert(OnSpawningAgentAdded);
		group.GetOnAllDelayedEntitySpawned().Insert(OnRosterSpawnQueueCompleted);
		m_aSpawnAuditGroups.Insert(group);
		m_aSpawnAuditLastLoggedAtMs.Insert(0);
		m_aSpawnObserverGenerations.Insert(slot.GetSpawnGeneration());

		AICF_Stage2Diagnostics.Info(
			"SPAWN_BOUND",
			string.Format(
				"faction=%1 slot=%2 generation=%3 group=%4 kind=%5",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				GroupKey(group),
				deploymentKind));

		// In 1.8 this request transfers transient navmesh/AI-budget retries to
		// SCR_AIWorld. It intentionally happens after the managed identity and
		// generation observers above are installed.
		int expectedSize = slot.GetDeploymentSize();
		int boundGeneration = slot.GetSpawnGeneration();
		if (!m_GroupSpawner ||
			!slot.MarkRosterSpawnRequested(expectedSize) ||
			!m_GroupSpawner.BeginBoundRosterSpawn(this, factionState, slot, group, expectedSize))
		{
			AICF_Stage1Diagnostics.Error(
				"ROSTER_SPAWN_REQUEST_FAILED",
				string.Format(
					"faction=%1 slot=%2 generation=%3 group=%4 expected=%5",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					slot.GetSpawnGeneration(),
					GroupKey(group),
					expectedSize));
			DetachSpawnObservers(group);
			return false;
		}

		if (!IsCurrentRosterSpawnOwner(factionState, slot, group, boundGeneration))
		{
			AICF_Stage1Diagnostics.Warning("ROSTER_SPAWN_SCOPE_CANCELLED",
				string.Format("slot=%1 generation=%2 group=%3", slot.GetSlotId(), boundGeneration, GroupKey(group)));
			return true;
		}

		AICF_Stage1Diagnostics.Info(
			"ROSTER_SPAWN_REQUESTED",
			string.Format(
				"faction=%1 slot=%2 slot_key=%3 generation=%4 group=%5 expected=%6 spawning_pending=%7 pending_source=AICF_EXPECTED_MINUS_ACTUAL owner=%8",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				slot.GetSlotKey(),
				slot.GetSpawnGeneration(),
				GroupKey(group),
				expectedSize,
				Math.Max(0, expectedSize - group.GetAgentsCount()),
				group.AICF_GetRosterSpawnOwner()));
		return true;
	}

	bool IsCurrentRosterSpawnOwner(AICF_FactionState state, AICF_GroupSlot slot, SCR_AIGroup group, int generation)
	{
		if (!Replication.IsServer() || s_ActiveController != this || m_bStopped || !m_bStarted ||
			!state || (state != m_USState && state != m_USSRState) || !slot || !group ||
			state.GetSlot(slot.GetSlotId()) != slot || slot.GetGroup() != group ||
			slot.GetState() != AICF_EGroupSlotState.SPAWNING || slot.GetSpawnGeneration() != generation)
			return false;
		return true;
	}

	protected bool IsGroupBoundElsewhere(SCR_AIGroup group, AICF_GroupSlot expectedSlot)
	{
		return IsGroupBoundInFaction(m_USState, group, expectedSlot) ||
			IsGroupBoundInFaction(m_USSRState, group, expectedSlot);
	}

	protected bool IsGroupBoundInFaction(
		AICF_FactionState factionState,
		SCR_AIGroup group,
		AICF_GroupSlot expectedSlot)
	{
		if (!factionState || !group)
			return false;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot != expectedSlot && slot.GetGroup() == group)
				return true;
		}

		return false;
	}

	protected void OnSpawningAgentAdded(AIAgent agent)
	{
		if (m_bStopped || !agent)
			return;

		SCR_AIGroup group = SCR_AIGroup.Cast(agent.GetParentGroup());
		AICF_FactionState factionState;
		SCR_CampaignFaction faction;
		AICF_GroupSlot slot;
		if (!group || !FindManagedGroup(group, factionState, faction, slot) ||
			!slot || slot.GetState() != AICF_EGroupSlotState.SPAWNING ||
			!IsCurrentSpawnObserverGeneration(group, slot))
		{
			return;
		}

		slot.ObserveRosterAgent(agent, true);
	}

	protected void OnRosterSpawnQueueCompleted(SCR_AIGroup group)
	{
		if (m_bStopped || !group)
			return;

		AICF_FactionState factionState;
		SCR_CampaignFaction faction;
		AICF_GroupSlot slot;
		if (!FindManagedGroup(group, factionState, faction, slot) ||
			!slot || slot.GetState() != AICF_EGroupSlotState.SPAWNING ||
			!IsCurrentSpawnObserverGeneration(group, slot))
		{
			return;
		}

		slot.MarkRosterCompletionCallbackObserved();
	}

	protected bool IsCurrentSpawnObserverGeneration(SCR_AIGroup group, AICF_GroupSlot slot)
	{
		int observerIndex = m_aSpawnAuditGroups.Find(group);
		return observerIndex >= 0 && observerIndex < m_aSpawnObserverGenerations.Count() &&
			slot && m_aSpawnObserverGenerations[observerIndex] == slot.GetSpawnGeneration();
	}

	protected void DetachSpawnObservers(SCR_AIGroup group)
	{
		if (!group)
			return;

		group.GetOnAgentAdded().Remove(OnSpawningAgentAdded);
		group.GetOnAllDelayedEntitySpawned().Remove(OnRosterSpawnQueueCompleted);
		int auditIndex = m_aSpawnAuditGroups.Find(group);
		if (auditIndex >= 0)
		{
			m_aSpawnAuditGroups.Remove(auditIndex);
			if (auditIndex < m_aSpawnAuditLastLoggedAtMs.Count())
				m_aSpawnAuditLastLoggedAtMs.Remove(auditIndex);
			if (auditIndex < m_aSpawnObserverGenerations.Count())
				m_aSpawnObserverGenerations.Remove(auditIndex);
		}
	}

	protected void MaybeLogSpawnAudit(
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		bool force,
		string trigger = "PERIODIC")
	{
		if (!faction || !slot || slot.GetState() != AICF_EGroupSlotState.SPAWNING)
			return;

		SCR_AIGroup group = slot.GetGroup();
		int auditIndex = m_aSpawnAuditGroups.Find(group);
		int nowMs = System.GetTickCount();
		if (!force)
		{
			if (auditIndex < 0 || auditIndex >= m_aSpawnAuditLastLoggedAtMs.Count())
				return;
			int lastLoggedAtMs = m_aSpawnAuditLastLoggedAtMs[auditIndex];
			if (lastLoggedAtMs > 0 && System.GetTickCount(lastLoggedAtMs) < GROUP_SPAWN_AUDIT_INTERVAL_MS)
				return;
		}

		if (auditIndex >= 0 && auditIndex < m_aSpawnAuditLastLoggedAtMs.Count())
			m_aSpawnAuditLastLoggedAtMs[auditIndex] = nowMs;
		AICF_Stage1Diagnostics.Info(
			"GROUP_SPAWN_AUDIT",
			string.Format("trigger=%1 %2", trigger, BuildGroupSpawnSnapshot(faction, slot)));
	}

	protected void AuditAllSpawningGroups(string trigger)
	{
		AuditFactionSpawningGroups(m_USState, m_USFaction, trigger);
		AuditFactionSpawningGroups(m_USSRState, m_USSRFaction, trigger);
	}

	protected void AuditFactionSpawningGroups(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		string trigger)
	{
		if (!factionState || !faction)
			return;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot.GetState() == AICF_EGroupSlotState.SPAWNING)
				MaybeLogSpawnAudit(faction, slot, true, trigger);
		}
	}

	protected string BuildGroupSpawnSnapshot(
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot)
	{
		return AICF_GroupRuntime.BuildSpawnSnapshot(
			faction,
			slot,
			slot.GetDeploymentSize());
	}

	protected string ResolveIncompleteRosterReason(
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot)
	{
		return AICF_GroupRuntime.ResolveSpawnIncompleteReason(
			faction,
			slot,
			slot.GetDeploymentSize());
	}

	protected int CountConcurrentReplacementSpawns()
	{
		return CountFactionReplacementSpawns(m_USState) + CountFactionReplacementSpawns(m_USSRState);
	}

	protected int CountFactionReplacementSpawns(AICF_FactionState factionState)
	{
		if (!factionState)
			return 0;

		int count;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot.GetState() == AICF_EGroupSlotState.SPAWNING && slot.IsReplacementDeployment())
				count++;
		}

		return count;
	}

	protected void HandleSpawnTimeout(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot)
	{
		bool replacement = slot.IsReplacementDeployment();
		SCR_AIGroup group = slot.GetGroup();
		// Preserve the immutable failure evidence before callbacks, entity identity,
		// member references, or the slot generation context are cleared.
		int failedGeneration = slot.GetSpawnGeneration();
		string failedGroupKey = GroupKey(group);
		string incompleteReason = ResolveIncompleteRosterReason(faction, slot);
		string timeoutSnapshot = string.Format(
			"timeout_ms=%1 %2",
			GROUP_SPAWN_TIMEOUT_MS,
			BuildGroupSpawnSnapshot(faction, slot));
		AICF_Stage1Diagnostics.Error("GROUP_SPAWN_TIMEOUT", timeoutSnapshot);
		if (!replacement)
			AuditAllSpawningGroups("INITIAL_TIMEOUT_ABORT");
		DetachSpawnObservers(group);
		if (group)
		{
			m_ManagedAILODPolicy.Release(group);
			group.GetOnEmpty().Remove(OnGroupEmpty);
			RplComponent.DeleteRplEntity(group, false);
		}

		if (replacement)
			AbortReplacementAttempt(factionState, faction, slot, "SPAWN_TIMEOUT");

		if (!slot.MarkDestroyed())
			return;

		if (!replacement)
		{
			Fail(
				"INITIAL_GROUP_SPAWN_TIMEOUT",
				string.Format(
					"faction=%1 slot=%2 generation=%3 group=%4 reason=%5",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					failedGeneration,
					failedGroupKey,
					incompleteReason));
			return;
		}

		slot.BeginReinforcementWait(System.GetTickCount() + GetReplacementRetryMs());
	}

	protected void HandleInvalidRoster(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		int actualCount,
		int factionMismatchCount,
		int nonAliveCount)
	{
		bool replacement = slot.IsReplacementDeployment();
		SCR_AIGroup group = slot.GetGroup();
		DetachSpawnObservers(group);
		if (group)
		{
			m_ManagedAILODPolicy.Release(group);
			group.GetOnEmpty().Remove(OnGroupEmpty);
			RplComponent.DeleteRplEntity(group, false);
		}

		if (replacement)
			AbortReplacementAttempt(factionState, faction, slot, "INVALID_ROSTER");
		if (!slot.MarkDestroyed())
			return;

		string deploymentKind = "INITIAL";
		if (replacement)
			deploymentKind = "REPLACEMENT";
		AICF_Stage35Diagnostics.Error(
			"GROUP_ROSTER_REJECTED",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 actual=%4 expected=%5 faction_mismatches=%6 non_alive=%7 deployment=%8",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				actualCount,
				slot.GetDeploymentSize(),
				factionMismatchCount,
				nonAliveCount,
				deploymentKind));

		if (!replacement)
		{
			Fail(
				"INITIAL_GROUP_ROSTER_INVALID",
				string.Format(
					"faction=%1 slot=%2 actual=%3 expected=%4 mismatches=%5 non_alive=%6",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					actualCount,
					slot.GetDeploymentSize(),
					factionMismatchCount,
					nonAliveCount));
			return;
		}
		slot.BeginReinforcementWait(System.GetTickCount() + GetReplacementRetryMs());
	}

	protected void HandleLostReadyGroup(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot)
	{
		SCR_CampaignMilitaryBaseComponent savedTargetBase = slot.GetTargetBase();
		if (slot.IsReplacementDeployment())
			AbortReplacementAttempt(factionState, faction, slot, "READY_GROUP_LOST");

		if (slot.HasPendingOrderRecovery())
		{
			RecordPendingOrderVerificationFailure(
				slot,
				faction,
				"GROUP_LOST");
		}
		m_OrderPlanner.ClearOrder(slot);
		if (!slot.MarkDestroyed())
			return;

		AICF_Stage1Diagnostics.Error(
			"READY_GROUP_LOST",
			string.Format("faction=%1 slot=%2", faction.GetFactionKey(), slot.GetSlotId()));
		int readyAtMs = System.GetTickCount() + m_Config.GetReinforcementDelayMs();
		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			readyAtMs = System.GetTickCount();
		slot.BeginReinforcementWait(readyAtMs);
		BeginEconomyReinforcementRequest(faction, slot, savedTargetBase);
	}

	protected void OnGroupEmpty(AIGroup rawGroup)
	{
		if (m_bStopped || !Replication.IsServer())
			return;

		SCR_AIGroup group = SCR_AIGroup.Cast(rawGroup);
		if (!group)
			return;

		m_ManagedAILODPolicy.Release(group);
		group.GetOnEmpty().Remove(OnGroupEmpty);

		AICF_FactionState factionState;
		SCR_CampaignFaction faction;
		AICF_GroupSlot slot;
		if (!FindManagedGroup(group, factionState, faction, slot))
		{
			AICF_Stage1Diagnostics.Warning("GROUP_EMPTY_UNMANAGED", string.Format("group=%1", GroupKey(group)));
			return;
		}

		string groupKey = GroupKey(group);
		SCR_CampaignMilitaryBaseComponent savedTargetBase = slot.GetTargetBase();
		if (m_VehicleCoordinator) m_VehicleCoordinator.ObserveNativeGroupEmpty(slot, faction);
		if (slot.IsReplacementDeployment())
			AbortReplacementAttempt(factionState, faction, slot, "GROUP_EMPTY");
		if (slot.HasPendingOrderRecovery())
		{
			RecordPendingOrderVerificationFailure(
				slot,
				faction,
				"GROUP_EMPTY");
		}
		m_OrderPlanner.ClearOrder(slot);
		if (!slot.MarkDestroyed())
			return;

		int readyAtAbsoluteMs = System.GetTickCount() + m_Config.GetReinforcementDelayMs();
		if (m_EconomySystem && m_EconomySystem.IsEnabled())
			readyAtAbsoluteMs = System.GetTickCount();
		slot.BeginReinforcementWait(readyAtAbsoluteMs);
		BeginEconomyReinforcementRequest(faction, slot, savedTargetBase);
		int emptyAtElapsedMs = AICF_Stage1Diagnostics.GetElapsedMs();

		AICF_Stage1Diagnostics.InfoAt(
			"GROUP_EMPTY",
			string.Format("faction=%1 slot=%2 group=%3", faction.GetFactionKey(), slot.GetSlotId(), groupKey),
			emptyAtElapsedMs);
		AICF_Stage1Diagnostics.InfoAt(
			"REINFORCEMENT_SCHEDULED",
			string.Format(
				"faction=%1 slot=%2 ready_at_ms=%3 delay_ms=%4",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				emptyAtElapsedMs + m_Config.GetReinforcementDelayMs(),
				m_Config.GetReinforcementDelayMs()),
			emptyAtElapsedMs);

		EvaluateVictory();
	}

	protected bool FindManagedGroup(
		SCR_AIGroup group,
		out AICF_FactionState factionState,
		out SCR_CampaignFaction faction,
		out AICF_GroupSlot slot)
	{
		factionState = m_USState;
		faction = m_USFaction;
		slot = m_USState.FindSlotByGroup(group);
		if (slot)
			return true;

		factionState = m_USSRState;
		faction = m_USSRFaction;
		slot = m_USSRState.FindSlotByGroup(group);
		return slot != null;
	}

	protected void CommanderTick()
	{
		if (m_bStopped || !m_Campaign || !m_Campaign.IsRunning())
			return;

		if (m_bGraphRebuildNeeded)
		{
			// A base event already owns a one-second delayed rebuild. Do not race that
			// callback or revalidate against a stale graph and bypass retarget telemetry.
			if (!m_bReplanScheduled)
				ReplanAfterBaseChange();

			if (m_bGraphRebuildNeeded)
				return;
		}

		// One shared callqueue visits faction-scoped commanders in a stable order.
		// Player-commanded factions still receive authority maintenance so an
		// invalid player target converges to SYSTEM_HOLD without selecting a base.
		if (m_USAICommander)
		{
			if (m_USAICommander.Tick(this, "COMMANDER_REPLAN"))
				return;
		}
		else if (RevalidateFactionOrders(
			m_USState,
			m_USFaction,
			"COMMANDER_REPLAN"))
		{
			return;
		}

		if (m_USSRAICommander)
		{
			if (m_USSRAICommander.Tick(this, "COMMANDER_REPLAN"))
				return;
		}
		else
		{
			RevalidateFactionOrders(
				m_USSRState,
				m_USSRFaction,
				"COMMANDER_REPLAN");
		}

	}

	bool RunAICommanderTick(AICF_AICommander commander, string reason)
	{
		if (m_bStopped || !commander || !commander.IsEnabled())
			return false;
		if (commander == m_USAICommander &&
			commander.GetFactionState() == m_USState &&
			commander.GetFaction() == m_USFaction)
		{
			return RevalidateFactionOrders(
				m_USState,
				m_USFaction,
				reason,
				commander);
		}
		if (commander == m_USSRAICommander &&
			commander.GetFactionState() == m_USSRState &&
			commander.GetFaction() == m_USSRFaction)
		{
			return RevalidateFactionOrders(
				m_USSRState,
				m_USSRFaction,
				reason,
				commander);
		}

		AICF_Stage1Diagnostics.Error(
			"COMMAND_AUTHORITY_SCOPE_REJECTED",
			string.Format(
				"faction=%1 reason=COMMANDER_SCOPE_IDENTITY_MISMATCH",
				commander.GetFactionKey()));
		return false;
	}

	protected void AuditActiveFactionTasking(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction)
	{
		if (!m_Config.GetActiveForcesRolesEnabled() || !factionState || !faction)
			return;

		SCR_CampaignMilitaryBaseComponent mainBase = faction.GetMainBase();
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && (slot.IsRecruitingInfantry() || slot.IsResupplyingEquipment()))
				continue;
			if (!slot)
				continue;
			if (!slot.IsCombatReady())
			{
				slot.ObserveUnexplainedMobIdle(false);
				slot.ObserveMeaningfulTaskLoss(false);
				slot.ObserveMobIdleSuppression(string.Empty);
				continue;
			}
			if (slot.IsAwaitingPlayerCommand())
			{
				slot.ObserveUnexplainedMobIdle(false);
				slot.ObserveMeaningfulTaskLoss(false);
				slot.ObserveMobIdleSuppression("AWAITING_PLAYER_COMMAND");
				continue;
			}
			int alive = AICF_GroupRuntime.CountAliveAgents(slot.GetGroup());
			if (alive <= 0)
			{
				// Empty groups are handled by the lifecycle/reinforcement path. They
				// cannot lose or recover an executable authority task.
				slot.ObserveUnexplainedMobIdle(false);
				slot.ObserveMeaningfulTaskLoss(false);
				slot.ObserveMobIdleSuppression(string.Empty);
				continue;
			}

			IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
			bool atMob = false;
			float distanceToMobMeters = -1.0;
			int mobEnvelopeAliveMembers;
			int mobEnvelopeInsideMembers;
			int commanderMotionAgeMs = 0;
			if (leader && mainBase && mainBase.GetOwner())
			{
				if (TryObserveGroupMobEnvelope(
					slot.GetGroup(),
					mainBase.GetOwner().GetOrigin(),
					distanceToMobMeters,
					mobEnvelopeAliveMembers,
					mobEnvelopeInsideMembers))
				{
					// Egress is complete only when every living member has cleared the
					// envelope. A lagging member must not be hidden by a leader-only sample.
					atMob = mobEnvelopeInsideMembers > 0;
				}
				else
				{
					distanceToMobMeters = Math.Sqrt(vector.DistanceSqXZ(
						leader.GetOrigin(),
						mainBase.GetOwner().GetOrigin()));
					atMob = distanceToMobMeters <= STUCK_WATCHDOG_IGNORE_RADIUS_METERS;
				}
				commanderMotionAgeMs = slot.ObserveCommanderMotion(
					leader.GetOrigin(),
					m_Stage2Config.GetStuckProgressMeters());
			}
			if (!atMob && mobEnvelopeAliveMembers > 0 &&
				mobEnvelopeInsideMembers == 0 && slot.IsMobEgressHiddenMutationConsumed())
			{
				// Teleport is applied after the submitting frame. This later full-roster
				// observation closes that recovery episode and safely rearms recovery if
				// the group subsequently enters the MOB again under the same assignment.
				AICF_Stage35Diagnostics.Info(
					"MOB_EGRESS_HIDDEN_RECOVERY_PHYSICALLY_CONFIRMED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 alive_members=%6 outside_members=%7 distance_to_mob_m=%8 episode=COMPLETED",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						slot.GetStrategicAssignmentRevision(),
						mobEnvelopeAliveMembers,
						mobEnvelopeAliveMembers,
						distanceToMobMeters));
				slot.ObserveUnexplainedMobIdle(false);
				slot.ResetMobEgressRecovery(true);
			}

			AICF_VehicleSlotView vehicleView;
			if (m_VehicleCoordinator)
				vehicleView = m_VehicleCoordinator.GetSlotView(slot);
			bool vehicleLifecycle = IsBoundedVehicleLifecycle(vehicleView);
			bool safeVehicleSpawnWait = IsSafeVehicleSpawnWait(vehicleView);
			// Завершённый участок подхода сначала продолжает planner. Иначе быстрый
			// task audit объявит обычное прибытие потерей приказа раньше reliability tick.
			if (slot.IsApproachRouteWaypoint() && !slot.HasPendingOrderRecovery() && (!m_VehicleCoordinator ||
				(!m_VehicleCoordinator.IsControllingMovement(slot) && !m_VehicleCoordinator.IsRestorePending(slot))))
				m_OrderPlanner.TryAdvanceStuckRoute(slot, faction);
			bool infantryWaypointBound = IsWaypointBoundToGroup(slot.GetGroup(), slot.GetWaypoint());
			bool vehicleWaypointBound = vehicleView && vehicleView.GetVehicleWaypoint() &&
				IsWaypointBoundToGroup(slot.GetGroup(), vehicleView.GetVehicleWaypoint());
			string allowedIdleReason = ResolveAllowedIdleReason(
				slot,
				mainBase,
				vehicleLifecycle,
				safeVehicleSpawnWait);
			bool allowedException = allowedIdleReason != "NONE";
			bool meaningfulTask = HasMeaningfulTask(slot, vehicleView);
			bool meaningfulTaskLossWasReported = slot.HasReportedMeaningfulTaskLoss();
			int reportedTaskLossEpisode = slot.GetMeaningfulTaskLossEpisode();
			int reportedTaskLossAssignmentRevision =
				slot.GetReportedMeaningfulTaskLossAssignmentRevision();
			string reportedTaskLossWaypointId =
				slot.GetReportedMeaningfulTaskLossWaypointId();
			int currentAssignmentRevision = slot.GetStrategicAssignmentRevision();
			int previousTasklessAgeMs = slot.GetMeaningfulTaskLostAgeMs();
			int tasklessAgeMs = slot.ObserveMeaningfulTaskLoss(!meaningfulTask, UPDATE_INTERVAL_MS);
			int taskLossGraceMs = Math.Max(
				UPDATE_INTERVAL_MS,
				m_Stage2Config.GetReliabilityIntervalMs());
			string vehicleState = "NONE";
			if (vehicleView)
				vehicleState = vehicleView.GetPhase();
			AIWaypoint meaningfulTaskWaypoint = slot.GetWaypoint();
			if (!meaningfulTaskWaypoint && vehicleView)
				meaningfulTaskWaypoint = vehicleView.GetVehicleWaypoint();
			string meaningfulTaskWaypointId = WaypointKey(meaningfulTaskWaypoint);

			if (!meaningfulTask && tasklessAgeMs >= taskLossGraceMs &&
				slot.MarkMeaningfulTaskLossReported(
					currentAssignmentRevision,
					meaningfulTaskWaypointId))
			{
				string taskLostLine = string.Format(
					"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 alive=%5 target=%6 role=%7 posture=%8 vehicle_state=%9",
					faction.GetFactionKey(),
					slot.GetSlotKey(),
					slot.GetSlotId(),
					slot.GetSpawnGeneration(),
					alive,
					AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
					AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
					slot.GetOperationalPosture(),
					vehicleState);
				taskLostLine += string.Format(
					" infantry_waypoint=%1 vehicle_waypoint=%2 loss_trigger=AUTHORITY_TASK_AUDIT loss_reason=NO_EXECUTABLE_WAYPOINT taskless_age_ms=%3 at_mob=%4",
					infantryWaypointBound,
					vehicleWaypointBound,
					tasklessAgeMs,
					atMob);
				taskLostLine += string.Format(
					" loss_grace_ms=%1 assignment_revision=%2 task_waypoint=%3 loss_episode=%4",
					taskLossGraceMs,
					currentAssignmentRevision,
					meaningfulTaskWaypointId,
					slot.GetMeaningfulTaskLossEpisode());
				AICF_Stage35Diagnostics.Warning("MEANINGFUL_TASK_LOST", taskLostLine);
			}
			else if (meaningfulTask && previousTasklessAgeMs > 0 &&
				meaningfulTaskLossWasReported &&
				reportedTaskLossAssignmentRevision == currentAssignmentRevision)
			{
				AICF_Stage35Diagnostics.Info(
					"MEANINGFUL_TASK_RECOVERED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 target=%5 vehicle_state=%6 taskless_age_ms=%7 infantry_waypoint=%8 vehicle_waypoint=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
						vehicleState,
						previousTasklessAgeMs,
						infantryWaypointBound,
						vehicleWaypointBound) + string.Format(
						" alive=%1 role=%2 posture=%3 at_mob=%4",
						alive,
						AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
						slot.GetOperationalPosture(),
						atMob) + string.Format(
						" assignment_revision=%1 task_waypoint=%2 loss_episode=%3 lost_task_waypoint=%4",
						currentAssignmentRevision,
						meaningfulTaskWaypointId,
						reportedTaskLossEpisode,
						reportedTaskLossWaypointId));
			}

			bool vehicleOwnsTaskRepair = vehicleView &&
				(vehicleView.IsControllingMovement() || vehicleView.IsRestorePending());
			bool repairSucceeded = false;
			if (!meaningfulTask && !vehicleOwnsTaskRepair)
				repairSucceeded = TryRecoverOrder(
					factionState,
					slot,
					faction,
					"MEANINGFUL_TASK_LOST");

			int taskDeadlineMs = 2 * m_Config.GetCommanderIntervalMs();
			if (!meaningfulTask && !repairSucceeded && tasklessAgeMs >= taskDeadlineMs && slot.MarkMeaningfulTaskDeadlineReported())
			{
				AICF_Stage35Diagnostics.Error(
					"MEANINGFUL_TASK_DEADLINE_MISSED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 taskless_age_ms=%5 deadline_ms=%6 target=%7 vehicle_state=%8 at_mob=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						tasklessAgeMs,
						taskDeadlineMs,
						AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
						vehicleState,
						atMob));
			}

			string suppressionRule = allowedIdleReason;
			if (!atMob)
				suppressionRule = "OUTSIDE_MOB";
			else if (!allowedException)
				suppressionRule = string.Empty;
			if (slot.ObserveMobIdleSuppression(suppressionRule))
			{
				AICF_Stage35Diagnostics.Info(
					"IDLE_DEADLINE_SUPPRESSED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 scope=MOB suppression_rule=%4 at_mob=%5 distance_to_mob_m=%6 meaningful_task=%7 allowed_idle_reason=%8 vehicle_state=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						suppressionRule,
						atMob,
						distanceToMobMeters,
						meaningfulTask,
						allowedIdleReason,
						vehicleState) + string.Format(
						" taskless_age_ms=%1 suppression_active=%2",
						tasklessAgeMs,
						!suppressionRule.IsEmpty()));
			}
			// MOB presence remains bounded, but real outward route progress is not an
			// egress failure at the first deadline. Stalled groups receive an early
			// identity-preserving nudge and, behind strict player/LOS/combat fences, one
			// last-resort hidden relocation before the extended hard deadline.
			bool internalTask = AICF_PlayerMobHoldPolicy.HasCurrentInternalTask(slot, mainBase, STUCK_WATCHDOG_IGNORE_RADIUS_METERS);
			bool mobPresenceRequiresEgress = atMob && !allowedException && !internalTask;
			int commanderIntervalMs = m_Config.GetCommanderIntervalMs();
			int outwardProgressAgeMs = slot.ObserveMobEgressOutwardProgress(
				mobPresenceRequiresEgress,
				distanceToMobMeters,
				m_Stage2Config.GetStuckProgressMeters());
			bool recentOutwardProgress = outwardProgressAgeMs < commanderIntervalMs;
			// The deadline measures stalled MOB presence, not useful travel through the
			// MOB envelope. Any measured outward progress resets the stall episode and
			// the hard deadline begins only after that progress stops.
			int mobPresenceMs = slot.ObserveUnexplainedMobIdle(
				mobPresenceRequiresEgress && !recentOutwardProgress,
				UPDATE_INTERVAL_MS);
			int softNudgeDeadlineMs = commanderIntervalMs;
			int egressDeadlineMs = 2 * commanderIntervalMs;
			int hardDeadlineMs = MOB_EGRESS_HARD_DEADLINE_INTERVALS * commanderIntervalMs;
			if (mobPresenceRequiresEgress && slot.IsMobEgressSafetyBlocked())
			{
				slot.ObserveUnexplainedMobIdle(false);
				if (!slot.CanAttemptMobEgressHiddenRecovery(MOB_EGRESS_HIDDEN_RETRY_MS))
				{
					ReportMobEgressSafetyHeartbeat(
						slot,
						faction,
						distanceToMobMeters,
						commanderMotionAgeMs,
						"RETRY_BACKOFF");
					continue;
				}
				string activeSafetyReason;
				float activeNearestPlayerMeters;
				float activeThreatMeasure;
				bool safetyClear = IsMobEgressSafetyClear(
					slot,
					mainBase,
					activeSafetyReason,
					activeNearestPlayerMeters,
					activeThreatMeasure);
				if (!safetyClear)
				{
					slot.ObserveMobEgressSafetyBlock(activeSafetyReason);
					slot.RecordMobEgressHiddenRecoveryAttempt(activeSafetyReason);
					ReportMobEgressSafetyHeartbeat(
						slot,
						faction,
						distanceToMobMeters,
						commanderMotionAgeMs,
						"SAFETY_STILL_BLOCKED");
					continue;
				}

				int safetyBlockedMs = slot.GetMobEgressSafetyBlockedAgeMs();
				string clearedSafetyReason = slot.GetMobEgressSafetyBlockReason();
				slot.ClearMobEgressSafetyBlock();
				slot.ResetMobEgressRecovery();
				bool safetyOrderRebuilt = false;
				if (!slot.HasPendingOrderRecovery() && !vehicleOwnsTaskRepair)
				{
					safetyOrderRebuilt = m_OrderPlanner.RebuildCurrentOrder(
						slot,
						faction,
						"MOB_EGRESS_SAFETY_CLEARED");
				}
				AICF_Stage35Diagnostics.Info(
					"MOB_EGRESS_SAFETY_CLEARED",
					string.Format(
						"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 assignment_revision=%6 blocker=%7 blocked_ms=%8",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetStableSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						slot.GetStrategicAssignmentRevision(),
						clearedSafetyReason,
						safetyBlockedMs) + string.Format(
						" nearest_player_m=%1 threat=%2 order_rebuilt=%3 deadline_state=RESTARTED next_action=BOUNDED_EGRESS_WAYPOINT",
						activeNearestPlayerMeters,
						activeThreatMeasure,
						safetyOrderRebuilt));
				continue;
			}

			if (mobPresenceRequiresEgress && mobPresenceMs >= softNudgeDeadlineMs &&
				!recentOutwardProgress && slot.MarkMobEgressSoftNudgeApplied())
			{
				bool normalized = m_GroupCohesionPolicy &&
					m_GroupCohesionPolicy.NormalizeAfterMovementFailure(slot.GetGroup());
				bool rebuilt = false;
				if (!slot.HasPendingOrderRecovery() && !vehicleOwnsTaskRepair)
				{
					rebuilt = m_OrderPlanner.RebuildCurrentOrder(
						slot,
						faction,
						"MOB_EGRESS_SOFT_NUDGE");
				}
				AICF_Stage35Diagnostics.Warning(
					"MOB_EGRESS_SOFT_NUDGE",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 target=%5 mob_presence_ms=%6 outward_progress_age_ms=%7 distance_to_mob_m=%8 best_distance_to_mob_m=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
						mobPresenceMs,
						outwardProgressAgeMs,
						distanceToMobMeters,
						slot.GetMobEgressBestDistanceFromMob()) + string.Format(
						" normalized=%1 order_rebuilt=%2 pending_verification=%3 vehicle_state=%4 action=IDENTITY_PRESERVING_REISSUE",
						normalized,
						rebuilt,
						slot.HasPendingOrderRecovery(),
						vehicleState));
			}

			if (mobPresenceMs < egressDeadlineMs)
			{
				continue;
			}

			if (recentOutwardProgress)
			{
				float progressingThreatMeasure;
				bool progressingCombatSafe = IsHiddenMobRecoveryCombatSafe(
					slot.GetGroup(),
					progressingThreatMeasure);
				string progressingCombatClearance = "BLOCKED";
				if (progressingCombatSafe)
					progressingCombatClearance = "CLEAR";
				int progressingRemainingHardMs = Math.Max(
					0,
					hardDeadlineMs - mobPresenceMs);
				if (slot.MarkMobEgressDeadlineDeferredReported())
				{
					AICF_Stage35Diagnostics.Warning(
						"MOB_EGRESS_DEADLINE_DEFERRED",
						string.Format(
							"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 mob_presence_ms=%5 egress_deadline_ms=%6 hard_deadline_ms=%7 remaining_hard_ms=%8",
							faction.GetFactionKey(),
							slot.GetSlotKey(),
							slot.GetSlotId(),
							slot.GetSpawnGeneration(),
							mobPresenceMs,
							egressDeadlineMs,
							hardDeadlineMs,
							progressingRemainingHardMs) + string.Format(
							" player_clearance=NOT_EVALUATED_PROGRESSING los_clearance=NOT_EVALUATED_PROGRESSING combat_clearance=%1 threat=%2 progress=RECENT_OUTWARD outward_progress_age_ms=%3 defer_reason=BOUNDED_PROGRESS_EXTENSION",
							progressingCombatClearance,
							progressingThreatMeasure,
							outwardProgressAgeMs));
				}
				if (slot.MarkMobEgressProgressExtensionReported())
				{
					AICF_Stage35Diagnostics.Warning(
						"MOB_EGRESS_DELAYED_PROGRESSING",
						string.Format(
							"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 target=%5 mob_presence_ms=%6 egress_deadline_ms=%7 hard_deadline_ms=%8 outward_progress_age_ms=%9",
							faction.GetFactionKey(),
							slot.GetSlotKey(),
							slot.GetSlotId(),
							slot.GetSpawnGeneration(),
							AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
							mobPresenceMs,
							egressDeadlineMs,
							hardDeadlineMs,
							outwardProgressAgeMs) + string.Format(
							" motion_age_ms=%1 distance_to_mob_m=%2 best_distance_to_mob_m=%3 action=BOUNDED_PROGRESS_EXTENSION",
							commanderMotionAgeMs,
							distanceToMobMeters,
							slot.GetMobEgressBestDistanceFromMob()));
				}
				if (mobPresenceMs < hardDeadlineMs)
					continue;
			}

			if (!recentOutwardProgress && mobPresenceMs < hardDeadlineMs &&
				!slot.IsMobEgressHiddenMutationConsumed() &&
				slot.CanAttemptMobEgressHiddenRecovery(MOB_EGRESS_HIDDEN_RETRY_MS))
			{
				string hiddenRejectionReason;
				vector hiddenDestination;
				float nearestPlayerMeters;
				int relocatedMembers;
				string playerClearance;
				string losClearance;
				string combatClearance;
				bool hiddenRecovered = TryApplyHiddenMobEgressRecovery(
					slot,
					faction,
					mainBase,
					hiddenDestination,
					nearestPlayerMeters,
					relocatedMembers,
					playerClearance,
					losClearance,
					combatClearance,
					hiddenRejectionReason);
				slot.RecordMobEgressHiddenRecoveryAttempt(hiddenRejectionReason);
				if (!hiddenRecovered && IsMobEgressSafetyRejection(hiddenRejectionReason))
				{
					slot.ObserveMobEgressSafetyBlock(
						NormalizeMobEgressSafetyReason(hiddenRejectionReason));
					slot.ObserveUnexplainedMobIdle(false);
					ReportMobEgressSafetyHeartbeat(
						slot,
						faction,
						distanceToMobMeters,
						commanderMotionAgeMs,
						"SAFETY_BLOCK_DETECTED");
					continue;
				}
				int stalledRemainingHardMs = Math.Max(0, hardDeadlineMs - mobPresenceMs);
				if (slot.MarkMobEgressDeadlineDeferredReported())
				{
					string stalledDeferReason = hiddenRejectionReason;
					if (hiddenRecovered)
						stalledDeferReason = "HIDDEN_RECOVERY_SUBMITTED";
					AICF_Stage35Diagnostics.Warning(
						"MOB_EGRESS_DEADLINE_DEFERRED",
						string.Format(
							"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 mob_presence_ms=%5 egress_deadline_ms=%6 hard_deadline_ms=%7 remaining_hard_ms=%8",
							faction.GetFactionKey(),
							slot.GetSlotKey(),
							slot.GetSlotId(),
							slot.GetSpawnGeneration(),
							mobPresenceMs,
							egressDeadlineMs,
							hardDeadlineMs,
							stalledRemainingHardMs) + string.Format(
							" player_clearance=%1 los_clearance=%2 combat_clearance=%3 progress=STALLED outward_progress_age_ms=%4 defer_reason=%5 nearest_player_m=%6",
							playerClearance,
							losClearance,
							combatClearance,
							outwardProgressAgeMs,
							stalledDeferReason,
							nearestPlayerMeters));
				}
				if (hiddenRecovered)
				{
					slot.ObserveUnexplainedMobIdle(false);
					slot.ResetMobEgressRecovery();
					continue;
				}

				AICF_Stage35Diagnostics.Info(
					"MOB_EGRESS_HIDDEN_RECOVERY_DEFERRED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 target=%5 mob_presence_ms=%6 hard_deadline_ms=%7 rejection=%8 nearest_player_m=%9",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
						mobPresenceMs,
						hardDeadlineMs,
						hiddenRejectionReason,
						nearestPlayerMeters) + string.Format(
						" destination=%1 relocated=%2 action=CONTINUE_BOUNDED_POLLING",
						hiddenDestination,
						relocatedMembers));
				continue;
			}
			if (!recentOutwardProgress && mobPresenceMs < hardDeadlineMs &&
				slot.MarkMobEgressDeadlineDeferredReported())
			{
				int retryRemainingHardMs = Math.Max(0, hardDeadlineMs - mobPresenceMs);
				AICF_Stage35Diagnostics.Warning(
					"MOB_EGRESS_DEADLINE_DEFERRED",
					string.Format(
						"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 mob_presence_ms=%5 egress_deadline_ms=%6 hard_deadline_ms=%7 remaining_hard_ms=%8",
						faction.GetFactionKey(),
						slot.GetSlotKey(),
						slot.GetSlotId(),
						slot.GetSpawnGeneration(),
						mobPresenceMs,
						egressDeadlineMs,
						hardDeadlineMs,
						retryRemainingHardMs) + string.Format(
						" player_clearance=NOT_EVALUATED_RETRY_BACKOFF los_clearance=NOT_EVALUATED_RETRY_BACKOFF combat_clearance=NOT_EVALUATED_RETRY_BACKOFF progress=STALLED outward_progress_age_ms=%1 defer_reason=HIDDEN_RECOVERY_RETRY_BACKOFF",
						outwardProgressAgeMs));
			}

			if (mobPresenceMs < hardDeadlineMs ||
				!slot.MarkUnexplainedMobIdleDeadlineReported())
			{
				continue;
			}

			string mobEgressLine = string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 role=%4 mob_presence_ms=%5 motion_age_ms=%6 egress_deadline_ms=%7 target=%8 waypoint=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
				mobPresenceMs,
				commanderMotionAgeMs,
				hardDeadlineMs,
				AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
				slot.GetWaypoint() != null);
			mobEgressLine += string.Format(
				" vehicle_state=%1 at_mob=%2 meaningful_task=%3 allowed_idle_reason=%4",
				vehicleState,
				atMob,
				meaningfulTask,
				allowedIdleReason) + string.Format(
				" outward_progress_age_ms=%1 best_distance_to_mob_m=%2 last_hidden_rejection=%3 recovery_policy=SOFT_NUDGE_THEN_HIDDEN_THEN_HARD_DEADLINE",
				outwardProgressAgeMs,
				slot.GetMobEgressBestDistanceFromMob(),
				slot.GetMobEgressLastHiddenRecoveryRejection());
			mobEgressLine += string.Format(" internal_task=%1 egress_required=%2", internalTask, mobPresenceRequiresEgress);
			AICF_Stage35Diagnostics.Error("MOB_EGRESS_DEADLINE_MISSED", mobEgressLine);
		}
	}

	protected bool TryObserveGroupMobEnvelope(
		SCR_AIGroup group,
		vector mobOrigin,
		out float closestMemberDistanceMeters,
		out int aliveMembers,
		out int insideMembers)
	{
		closestMemberDistanceMeters = -1.0;
		aliveMembers = 0;
		insideMembers = 0;
		if (!group)
			return false;

		array<AIAgent> agents = {};
		group.GetAgents(agents);
		int expectedAlive = AICF_GroupRuntime.CountAliveAgents(group);
		if (agents.IsEmpty() || expectedAlive <= 0)
			return false;

		for (int memberIndex; memberIndex < agents.Count(); memberIndex++)
		{
			AIAgent agent = agents[memberIndex];
			IEntity member;
			if (agent)
				member = agent.GetControlledEntity();
			if (!agent || agent.GetParentGroup() != group || !member)
				continue;

			float memberDistanceMeters = Math.Sqrt(vector.DistanceSqXZ(
				member.GetOrigin(),
				mobOrigin));
			aliveMembers++;
			if (closestMemberDistanceMeters < 0 ||
				memberDistanceMeters < closestMemberDistanceMeters)
			{
				closestMemberDistanceMeters = memberDistanceMeters;
			}
			if (memberDistanceMeters <= STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
				insideMembers++;
		}

		return aliveMembers == expectedAlive;
	}

	// Optional scenario executors provide their own live task and progress checks.
	protected bool HasIndependentInfantryTask(AICF_GroupSlot slot)
	{
		return false;
	}

	protected bool HasMeaningfulTask(
		AICF_GroupSlot slot,
		AICF_VehicleSlotView vehicleView)
	{
		if (!slot || !slot.HasStrategicDestination())
			return false;
		if (HasIndependentInfantryTask(slot))
			return true;
		// Awaiting command is an explicit safe state, not an authority task-loss
		// episode. ReliabilityTick independently verifies and repairs its physical
		// SYSTEM_HOLD waypoint without consuming generic task/stuck budgets.
		if (slot.IsAwaitingPlayerCommand())
			return true;
		if (vehicleView && vehicleView.IsPresetDestinationWait())
			return true;
		if (vehicleView && vehicleView.HasNativeCombatTask())
			return true;
		if (vehicleView && vehicleView.HasTacticalActorTask())
			return true;
		if (vehicleView && vehicleView.HasStagingActorTask())
			return true;
		if (IsWaypointBoundToGroup(slot.GetGroup(), slot.GetWaypoint()))
			return true;
		if (vehicleView && vehicleView.HasExecutableVehicleTask())
		{
			AIWaypoint vehicleWaypoint = vehicleView.GetVehicleWaypoint();
			if (!vehicleWaypoint)
				return vehicleView.GetPhase() == "BOARDING";
			return IsWaypointBoundToGroup(slot.GetGroup(), vehicleWaypoint);
		}
		return slot.IsPersistentStuckFieldHold();
	}

	protected bool IsSpawnStagingRecoveryCompatible(
		AICF_GroupSlot slot,
		AICF_VehicleSlotView vehicleView)
	{
		if (!slot || !vehicleView || vehicleView.GetPhase() != "APPROACHING_SITE")
			return false;
		AIWaypoint stagingWaypoint = vehicleView.GetVehicleWaypoint();
		return stagingWaypoint && IsWaypointBoundToGroup(slot.GetGroup(), stagingWaypoint);
	}

	// Last-resort recovery for a group that has made no material outward progress
	// for a full MOB deadline. It never replaces the group or any roster member.
	// Every source and destination is fenced against both player entities and LOS,
	// and the complete mutation is rejected during combat or vehicle transitions.
	protected bool TryApplyHiddenMobEgressRecovery(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		SCR_CampaignMilitaryBaseComponent mainBase,
		out vector recoveryDestination,
		out float nearestPlayerMeters,
		out int relocatedMembers,
		out string playerClearance,
		out string losClearance,
		out string combatClearance,
		out string rejectionReason)
	{
		recoveryDestination = vector.Zero;
		nearestPlayerMeters = -1.0;
		relocatedMembers = 0;
		playerClearance = "NOT_EVALUATED";
		losClearance = "NOT_EVALUATED";
		combatClearance = "NOT_EVALUATED";
		rejectionReason = string.Empty;
		if (!Replication.IsServer() || !GetGame() || !slot || !faction || !mainBase ||
			!mainBase.GetOwner() || !m_Stage3Config.GetHiddenRecoveryEnabled() ||
			!m_HiddenRecoveryWatchdog)
		{
			rejectionReason = "POLICY_OR_AUTHORITY_UNAVAILABLE";
			return false;
		}
		if (!m_OrderPlanner.CanRebuildAfterHiddenMobEgress(slot, faction))
		{
			rejectionReason = "ORDER_RECOVERY_OWNER_OR_TARGET_BLOCKED";
			return false;
		}

		SCR_AIGroup group = slot.GetGroup();
		AIWaypoint expectedWaypoint = slot.GetWaypoint();
		AICF_EOrderTargetKind expectedTargetKind = slot.GetTargetKind();
		SCR_CampaignMilitaryBaseComponent expectedTarget = slot.GetTargetBase();
		vector expectedTargetPosition = slot.GetTargetPosition();
		int expectedGeneration = slot.GetSpawnGeneration();
		int expectedAssignmentRevision = slot.GetStrategicAssignmentRevision();
		int expectedStrategicIntentRevision = slot.GetStrategicIntentRevision();
		AICF_EStrategicDecisionAuthority expectedDecisionAuthority =
			slot.GetDecisionAuthority();
		if (!group || !expectedWaypoint || !slot.HasStrategicDestination() ||
			group.GetFaction() != faction ||
			!AICF_VehicleBoardingMutationFence.IsAuthoritativeReplicatedEntity(group))
		{
			rejectionReason = "GROUP_IDENTITY_OR_AUTHORITY_INVALID";
			return false;
		}
		AICF_VehicleSlotView recoveryVehicleView;
		if (m_VehicleCoordinator)
			recoveryVehicleView = m_VehicleCoordinator.GetSlotView(slot);
		bool restorePending = recoveryVehicleView && recoveryVehicleView.IsRestorePending();
		bool movementOwnershipBlocks = recoveryVehicleView &&
			recoveryVehicleView.IsControllingMovement() &&
			!IsSpawnStagingRecoveryCompatible(slot, recoveryVehicleView);
		if (restorePending)
		{
			rejectionReason = "VEHICLE_ORDER_RESTORE_PENDING";
			return false;
		}
		if (movementOwnershipBlocks)
		{
			rejectionReason = "VEHICLE_MOVEMENT_OWNERSHIP_ACTIVE";
			return false;
		}

		float threatMeasure;
		bool combatSafe = IsHiddenMobRecoveryCombatSafe(group, threatMeasure);
		if (!combatSafe)
		{
			combatClearance = "BLOCKED";
			rejectionReason = string.Format("COMBAT_THREAT_%1", threatMeasure);
			return false;
		}
		combatClearance = "CLEAR";

		vector targetPosition;
		if (!m_OrderPlanner.TryResolveSlotTargetPosition(
			slot,
			expectedTarget,
			targetPosition))
		{
			rejectionReason = "TARGET_POSITION_UNAVAILABLE";
			return false;
		}

		vector mobOrigin = mainBase.GetOwner().GetOrigin();
		vector recoveryCenter;

		array<AIAgent> agents = {};
		group.GetAgents(agents);
		if (agents.IsEmpty() || agents.Count() != AICF_GroupRuntime.CountAliveAgents(group))
		{
			rejectionReason = "ROSTER_NOT_FULLY_ALIVE";
			return false;
		}

		array<AIAgent> relocationAgents = {};
		array<ChimeraCharacter> characters = {};
		array<vector> beforeOrigins = {};
		array<vector> destinations = {};
		float hiddenRadiusMeters = m_Stage3Config.GetHiddenRecoveryPlayerRadiusMeters();
		for (int memberIndex; memberIndex < agents.Count(); memberIndex++)
		{
			AIAgent agent = agents[memberIndex];
			ChimeraCharacter character;
			if (agent)
				character = ChimeraCharacter.Cast(agent.GetControlledEntity());
			FactionAffiliationComponent affiliation;
			Faction memberFaction;
			if (character)
			{
				affiliation = FactionAffiliationComponent.Cast(
					character.FindComponent(FactionAffiliationComponent));
				if (affiliation)
					memberFaction = affiliation.GetAffiliatedFaction();
			}
			if (!agent || agent.GetParentGroup() != group || !character ||
				!AICF_VehicleBoardingMutationFence.IsAuthoritativeAIEntity(character) ||
				!memberFaction || memberFaction.GetFactionKey() != faction.GetFactionKey())
			{
				rejectionReason = string.Format("MEMBER_IDENTITY_INVALID_%1", memberIndex);
				return false;
			}

			CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
			if (character.IsInVehicle() || CompartmentAccessComponent.GetVehicleIn(character) ||
				(access && (access.IsInCompartment() || access.IsGettingIn() || access.IsGettingOut())))
			{
				rejectionReason = string.Format("MEMBER_VEHICLE_TRANSITION_%1", memberIndex);
				return false;
			}
			vector memberOrigin = character.GetOrigin();
			if (vector.DistanceXZ(memberOrigin, mobOrigin) >
				STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
			{
				continue;
			}

			vector destination;
			if (!TryFindDistinctMobEgressDestination(
				group.GetWorld(),
				memberOrigin,
				targetPosition,
				mobOrigin,
				destinations,
				destination))
			{
				rejectionReason = string.Format(
					"DISTINCT_SAFE_TERRAIN_UNAVAILABLE_%1",
					memberIndex);
				return false;
			}

			float memberNearestPlayerMeters;
			string playerFenceReason;
			if (!m_HiddenRecoveryWatchdog.CanApplyHiddenRecovery(
				memberOrigin,
				destination,
				hiddenRadiusMeters,
				memberNearestPlayerMeters,
				playerFenceReason))
			{
				nearestPlayerMeters = memberNearestPlayerMeters;
				if (playerFenceReason.Contains("NEARBY"))
				{
					playerClearance = "BLOCKED";
					losClearance = "NOT_EVALUATED";
				}
				else if (playerFenceReason.Contains("LINE_OF_SIGHT"))
				{
					playerClearance = "CLEAR";
					losClearance = "BLOCKED";
				}
				else
				{
					playerClearance = "UNKNOWN";
					losClearance = "UNKNOWN";
				}
				rejectionReason = string.Format(
					"PLAYER_FENCE_%1_MEMBER_%2",
					playerFenceReason,
					memberIndex);
				return false;
			}
			if (memberNearestPlayerMeters >= 0 &&
				(nearestPlayerMeters < 0 || memberNearestPlayerMeters < nearestPlayerMeters))
			{
				nearestPlayerMeters = memberNearestPlayerMeters;
			}
			playerClearance = "CLEAR";
			losClearance = "CLEAR";
			if (destinations.IsEmpty())
			{
				recoveryCenter = destination;
				recoveryDestination = destination;
			}
			relocationAgents.Insert(agent);
			characters.Insert(character);
			beforeOrigins.Insert(memberOrigin);
			destinations.Insert(destination);
		}
		if (characters.IsEmpty())
		{
			playerClearance = "NOT_REQUIRED";
			losClearance = "NOT_REQUIRED";
			rejectionReason = "NO_MEMBERS_INSIDE_MOB";
			return false;
		}

		// Revalidate every immutable identity and all visibility/combat fences at the
		// commit boundary. The preflight above may have yielded several frames.
		array<AIAgent> commitRoster = {};
		group.GetAgents(commitRoster);
		if (slot.GetGroup() != group || slot.GetWaypoint() != expectedWaypoint ||
			slot.GetTargetKind() != expectedTargetKind ||
			slot.GetTargetBase() != expectedTarget ||
			(expectedTargetKind == AICF_EOrderTargetKind.POSITION &&
			slot.GetTargetPosition() != expectedTargetPosition) ||
			slot.GetDecisionAuthority() != expectedDecisionAuthority ||
			slot.GetStrategicIntentRevision() != expectedStrategicIntentRevision ||
			slot.GetSpawnGeneration() != expectedGeneration ||
			slot.GetStrategicAssignmentRevision() != expectedAssignmentRevision ||
			commitRoster.Count() != agents.Count() ||
			!IsHiddenMobRecoveryCombatSafe(group, threatMeasure))
		{
			combatClearance = "BLOCKED_OR_CONTEXT_CHANGED";
			rejectionReason = "COMMIT_CONTEXT_CHANGED";
			return false;
		}
		combatClearance = "CLEAR";
		for (int rosterIndex; rosterIndex < agents.Count(); rosterIndex++)
		{
			if (!commitRoster.Contains(agents[rosterIndex]))
			{
				rejectionReason = string.Format("COMMIT_ROSTER_CHANGED_%1", rosterIndex);
				return false;
			}
		}
		for (int commitIndex; commitIndex < characters.Count(); commitIndex++)
		{
			ChimeraCharacter commitCharacter = characters[commitIndex];
			if (!AICF_VehicleBoardingMutationFence.IsAuthoritativeAIEntity(commitCharacter) ||
				relocationAgents[commitIndex].GetParentGroup() != group ||
				relocationAgents[commitIndex].GetControlledEntity() != commitCharacter)
			{
				rejectionReason = string.Format("COMMIT_MEMBER_CHANGED_%1", commitIndex);
				return false;
			}
			vector commitOrigin = commitCharacter.GetOrigin();
			if (vector.DistanceXZ(commitOrigin, destinations[commitIndex]) >
				MOB_EGRESS_HIDDEN_MAX_HOP_METERS)
			{
				rejectionReason = string.Format("COMMIT_HOP_TOO_FAR_%1", commitIndex);
				return false;
			}
			if (vector.DistanceXZ(commitOrigin, mobOrigin) >
				STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
			{
				rejectionReason = string.Format("COMMIT_MEMBER_LEFT_MOB_%1", commitIndex);
				return false;
			}
			float commitNearestPlayerMeters;
			string commitFenceReason;
			if (!m_HiddenRecoveryWatchdog.CanApplyHiddenRecovery(
				commitOrigin,
				destinations[commitIndex],
				hiddenRadiusMeters,
				commitNearestPlayerMeters,
				commitFenceReason))
			{
				nearestPlayerMeters = commitNearestPlayerMeters;
				if (commitFenceReason.Contains("NEARBY"))
				{
					playerClearance = "BLOCKED";
					losClearance = "NOT_EVALUATED";
				}
				else if (commitFenceReason.Contains("LINE_OF_SIGHT"))
				{
					playerClearance = "CLEAR";
					losClearance = "BLOCKED";
				}
				else
				{
					playerClearance = "UNKNOWN";
					losClearance = "UNKNOWN";
				}
				rejectionReason = string.Format(
					"COMMIT_PLAYER_FENCE_%1_MEMBER_%2",
					commitFenceReason,
					commitIndex);
				return false;
			}
			beforeOrigins[commitIndex] = commitOrigin;
		}
		// A pending binding/order verification is allowed to coexist with the
		// read-only safety preflight above. Transfer ownership only at the actual
		// mutation boundary, so a blocked player/combat/identity fence preserves the
		// order-repair candidate and its accounting evidence.
		if (slot.HasPendingOrderRecovery())
		{
			string pendingVerificationKind = DescribePendingOrderVerificationKind(
				slot.PendingOrderRecoveryCountsAsReliabilityAttempt(),
				slot.PendingOrderRecoveryCountsAsStuckRecovery());
			AICF_Stage35Diagnostics.Warning(
				"MOB_EGRESS_HIDDEN_RECOVERY_OWNERSHIP_TAKEOVER",
				string.Format(
					"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 assignment_revision=%6 pending_verification=%7 action=SUPERSEDE_ORDER_RECOVERY",
					faction.GetFactionKey(),
					slot.GetSlotKey(),
					slot.GetStableSlotKey(),
					slot.GetSlotId(),
					slot.GetSpawnGeneration(),
					slot.GetStrategicAssignmentRevision(),
					pendingVerificationKind));
			SupersedePendingOrderRecovery(
				slot,
				faction,
				"MOB_EGRESS_HIDDEN_TAKEOVER");
		}

		AICF_Stage35Diagnostics.Warning(
			"MOB_EGRESS_HIDDEN_RECOVERY_ATTEMPTED",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 group=%6 waypoint=%7 target=%8 total_members=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				expectedGeneration,
				expectedAssignmentRevision,
				GroupKey(group),
				expectedWaypoint.GetID(),
				AICF_Stage1Diagnostics.BaseKey(expectedTarget),
				agents.Count()) + string.Format(
				" inside_members=%1 relocation_candidates=%2 destination=%3 nearest_player_m=%4 hidden_radius_m=%5 threat=%6 identity_preserved=1 roster_recreated=0",
				characters.Count(),
				characters.Count(),
				recoveryCenter,
				nearestPlayerMeters,
				hiddenRadiusMeters,
				threatMeasure));

		int exactMemberPostconditions;
		int exactIdentityPostconditions;
		// From this point onward the episode owns a side effect. Even a partial
		// postcondition must not be followed by another hidden teleport attempt.
		slot.MarkMobEgressHiddenMutationConsumed();
		for (int relocateIndex; relocateIndex < characters.Count(); relocateIndex++)
		{
			vector transform[4];
			characters[relocateIndex].GetWorldTransform(transform);
			transform[3] = destinations[relocateIndex];
			characters[relocateIndex].Teleport(transform);
			relocatedMembers++;
			vector afterOrigin = characters[relocateIndex].GetOrigin();
			bool outsideMob = vector.DistanceXZ(afterOrigin, mobOrigin) >
				STUCK_WATCHDOG_IGNORE_RADIUS_METERS;
			bool destinationExact = vector.DistanceXZ(
				afterOrigin,
				destinations[relocateIndex]) <= 2.0;
			bool identityExact = relocationAgents[relocateIndex].GetParentGroup() == group &&
				relocationAgents[relocateIndex].GetControlledEntity() == characters[relocateIndex];
			if (identityExact)
				exactIdentityPostconditions++;
			if (outsideMob && destinationExact && identityExact)
				exactMemberPostconditions++;
			AICF_Stage35Diagnostics.Info(
				"MOB_EGRESS_HIDDEN_RECOVERY_MEMBER",
				string.Format(
					"faction=%1 slot=%2 member_index=%3 entity=%4 before=%5 destination=%6 after=%7",
					faction.GetFactionKey(),
					slot.GetSlotKey(),
					relocateIndex,
					characters[relocateIndex].GetID(),
					beforeOrigins[relocateIndex],
					destinations[relocateIndex],
					afterOrigin) + string.Format(
					" outside_mob=%1 destination_exact=%2 identity_exact=%3",
					outsideMob,
					destinationExact,
					identityExact));
		}
		int allMembersOutsideCount;
		bool allMembersOutsideMob = true;
		for (int allMemberIndex; allMemberIndex < agents.Count(); allMemberIndex++)
		{
			AIAgent originalAgent = agents[allMemberIndex];
			ChimeraCharacter originalCharacter;
			if (originalAgent)
				originalCharacter = ChimeraCharacter.Cast(originalAgent.GetControlledEntity());
			bool originalIdentityExact = originalAgent && originalCharacter &&
				originalAgent.GetParentGroup() == group;
			bool originalMemberOutside = originalIdentityExact &&
				vector.DistanceXZ(originalCharacter.GetOrigin(), mobOrigin) >
				STUCK_WATCHDOG_IGNORE_RADIUS_METERS;
			if (originalMemberOutside)
				allMembersOutsideCount++;
			else
				allMembersOutsideMob = false;
		}
		bool normalized = m_GroupCohesionPolicy &&
			m_GroupCohesionPolicy.NormalizeAfterMovementFailure(group);
		// Перенос завершает старый эпизод поиска обходного endpoint.
		// Его revision не должен запрещать восстановление того же strategic intent.
		slot.ResetFalseCompletionRecovery();
		bool orderRebuilt = m_OrderPlanner.RebuildCurrentOrder(
			slot,
			faction,
			"MOB_EGRESS_HIDDEN_RECOVERY");
		int resultingAssignmentRevision = slot.GetStrategicAssignmentRevision();
		bool runtimeWaypointRevisionAdvanced =
			resultingAssignmentRevision == expectedAssignmentRevision + 1;
		bool strategicIdentityPreserved = slot.GetTargetKind() == expectedTargetKind &&
			slot.GetTargetBase() == expectedTarget &&
			(expectedTargetKind != AICF_EOrderTargetKind.POSITION ||
			slot.GetTargetPosition() == expectedTargetPosition) &&
			slot.GetDecisionAuthority() == expectedDecisionAuthority &&
			slot.GetStrategicIntentRevision() == expectedStrategicIntentRevision;

		bool submissionAccepted = relocatedMembers == characters.Count() &&
			exactIdentityPostconditions == characters.Count() && orderRebuilt &&
			slot.GetGroup() == group && slot.GetSpawnGeneration() == expectedGeneration &&
			runtimeWaypointRevisionAdvanced && strategicIdentityPreserved &&
			slot.GetWaypoint() != expectedWaypoint &&
			IsWaypointBoundToGroup(group, slot.GetWaypoint());
		AICF_Stage35Diagnostics.Info(
			"MOB_EGRESS_HIDDEN_RECOVERY_SUBMITTED",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 group=%6 target=%7 total_members=%8 inside_members=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				expectedGeneration,
				expectedAssignmentRevision,
				GroupKey(group),
				AICF_Stage1Diagnostics.BaseKey(expectedTarget),
				agents.Count(),
				characters.Count()) + string.Format(
				" relocated=%1 exact_identity_postconditions=%2 immediate_physical_postconditions=%3 all_members_outside_mob_immediate=%4 all_members_outside_count_immediate=%5 normalized=%6 order_rebuilt=%7 waypoint_bound=%8",
				relocatedMembers,
				exactIdentityPostconditions,
				exactMemberPostconditions,
				allMembersOutsideMob,
				allMembersOutsideCount,
				normalized,
				orderRebuilt,
				IsWaypointBoundToGroup(group, slot.GetWaypoint())) + string.Format(
				" submission_accepted=%1 physical_confirmation=DEFERRED_TO_NEXT_AUDIT identity_preserved=1 roster_recreated=0",
				submissionAccepted) + string.Format(
				" expected_assignment_revision=%1 result_assignment_revision=%2 runtime_waypoint_revision_advanced=%3 expected_intent_revision=%4 result_intent_revision=%5 strategic_identity_preserved=%6",
				expectedAssignmentRevision,
				resultingAssignmentRevision,
				runtimeWaypointRevisionAdvanced,
				expectedStrategicIntentRevision,
				slot.GetStrategicIntentRevision(),
				strategicIdentityPreserved));
		if (!submissionAccepted)
		{
			rejectionReason = "SUBMISSION_POSTCONDITION_FAILED";
			AICF_Stage35Diagnostics.Error(
				"MOB_EGRESS_HIDDEN_RECOVERY_SUBMISSION_FAILED",
				string.Format(
					"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 total_members=%6 inside_members=%7 relocated=%8 exact_identity_postconditions=%9",
					faction.GetFactionKey(),
					slot.GetSlotKey(),
					slot.GetSlotId(),
					expectedGeneration,
					expectedAssignmentRevision,
					agents.Count(),
					characters.Count(),
					relocatedMembers,
					exactIdentityPostconditions) + string.Format(
					" immediate_physical_postconditions=%1 all_members_outside_mob_immediate=%2 all_members_outside_count_immediate=%3 order_rebuilt=%4 waypoint_bound=%5 outcome=SUBMISSION_FAILED terminal=1 acceptance=FAIL next_action=HARD_DEADLINE_AUDIT",
					exactMemberPostconditions,
					allMembersOutsideMob,
					allMembersOutsideCount,
					orderRebuilt,
					IsWaypointBoundToGroup(group, slot.GetWaypoint())) + string.Format(
					" expected_assignment_revision=%1 result_assignment_revision=%2 runtime_waypoint_revision_advanced=%3 expected_intent_revision=%4 result_intent_revision=%5 strategic_identity_preserved=%6",
					expectedAssignmentRevision,
					resultingAssignmentRevision,
					runtimeWaypointRevisionAdvanced,
					expectedStrategicIntentRevision,
					slot.GetStrategicIntentRevision(),
					strategicIdentityPreserved));
			return false;
		}

		AICF_Stage35Diagnostics.Info(
			"MOB_EGRESS_HIDDEN_RECOVERY_ACCEPTED",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 group=%6 target=%7 total_members=%8 inside_members=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				expectedGeneration,
				expectedAssignmentRevision,
				GroupKey(group),
				AICF_Stage1Diagnostics.BaseKey(expectedTarget),
				agents.Count(),
				characters.Count()) + string.Format(
				" relocated=%1 exact_identity_postconditions=%2 immediate_physical_postconditions=%3 all_members_outside_mob_immediate=%4 all_members_outside_count_immediate=%5 physical_confirmation=DEFERRED_TO_NEXT_AUDIT terminal=1 identity_preserved=1 roster_recreated=0",
				relocatedMembers,
				exactIdentityPostconditions,
				exactMemberPostconditions,
				allMembersOutsideMob,
				allMembersOutsideCount) + string.Format(
				" expected_assignment_revision=%1 result_assignment_revision=%2 runtime_waypoint_revision_advanced=%3 expected_intent_revision=%4 result_intent_revision=%5 strategic_identity_preserved=%6",
				expectedAssignmentRevision,
				resultingAssignmentRevision,
				runtimeWaypointRevisionAdvanced,
				expectedStrategicIntentRevision,
				slot.GetStrategicIntentRevision(),
				strategicIdentityPreserved));
		return true;
	}

	protected bool TryFindDistinctMobEgressDestination(
		BaseWorld world,
		vector memberOrigin,
		vector targetPosition,
		vector mobOrigin,
		array<vector> reservedDestinations,
		out vector destination)
	{
		destination = vector.Zero;
		if (!world)
			return false;

		// Поиск от ближнего участка к дальнему: 50, 100, 150, 200 м.
		// Первый свободный участок завершает поиск, дальнего fallback к базе нет.
		vector forward = targetPosition - memberOrigin;
		forward[1] = 0;
		float targetDistance = forward.Length();
		if (targetDistance < 0.1)
			return false;
		forward.Normalize();
		for (int hopIndex = 1; hopIndex <= 4; hopIndex++)
		{
			float hopMeters = hopIndex * MOB_EGRESS_HIDDEN_HOP_STEP_METERS;
			vector searchCenter = memberOrigin + forward * Math.Min(hopMeters, targetDistance);
			array<vector> candidates = {};
			SCR_WorldTools.FindAllEmptyTerrainPositions(
				candidates,
				searchCenter,
				MOB_EGRESS_HIDDEN_SEARCH_RADIUS_METERS,
				0.75,
				2.0,
				maxResults: 32,
				flags: TraceFlags.ENTS | TraceFlags.OCEAN,
				world: world);

			foreach (vector candidate : candidates)
			{
				if (vector.DistanceXZ(candidate, memberOrigin) > hopMeters ||
					vector.DistanceXZ(candidate, targetPosition) >= targetDistance)
					continue;
				if (ChimeraWorldUtils.TryGetWaterSurfaceSimple(world, candidate) ||
					vector.DistanceXZ(candidate, mobOrigin) <= STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
				{
					continue;
				}
				bool overlapsReserved;
				foreach (vector reservedDestination : reservedDestinations)
				{
					if (vector.DistanceSqXZ(candidate, reservedDestination) < 2.25)
					{
						overlapsReserved = true;
						break;
					}
				}
				if (overlapsReserved)
					continue;
				destination = candidate;
				return true;
			}
			if (hopMeters >= targetDistance)
				break;
		}
		return false;
	}

	protected bool IsHiddenMobRecoveryCombatSafe(
		SCR_AIGroup group,
		out float threatMeasure)
	{
		threatMeasure = -1.0;
		if (!group)
			return false;

		SCR_AIGroupUtilityComponent utility = SCR_AIGroupUtilityComponent.Cast(
			group.FindComponent(SCR_AIGroupUtilityComponent));
		if (!utility)
			return false;

		threatMeasure = utility.GetThreatMeasure();
		return threatMeasure <= MOB_EGRESS_MAX_THREAT_MEASURE;
	}

	protected bool IsMobEgressSafetyRejection(string reason)
	{
		return reason.Contains("PLAYER_FENCE") || reason.Contains("COMBAT_THREAT");
	}

	protected string NormalizeMobEgressSafetyReason(string reason)
	{
		if (reason.Contains("PLAYER_FENCE"))
			return "PLAYER_FENCE";
		if (reason.Contains("COMBAT_THREAT"))
			return "COMBAT_THREAT";
		return reason;
	}

	protected bool IsMobEgressSafetyClear(
		AICF_GroupSlot slot,
		SCR_CampaignMilitaryBaseComponent mainBase,
		out string safetyReason,
		out float nearestPlayerMeters,
		out float threatMeasure)
	{
		safetyReason = string.Empty;
		nearestPlayerMeters = -1.0;
		threatMeasure = -1.0;
		if (!slot || !mainBase || !mainBase.GetOwner() || !m_HiddenRecoveryWatchdog)
		{
			safetyReason = "NO_CONFIRMED_SAFETY_BLOCK";
			return true;
		}
		SCR_AIGroup group = slot.GetGroup();
		if (!IsHiddenMobRecoveryCombatSafe(group, threatMeasure))
		{
			if (threatMeasure < 0)
			{
				safetyReason = "NO_CONFIRMED_SAFETY_BLOCK";
				return true;
			}
			safetyReason = "COMBAT_THREAT";
			return false;
		}

		vector targetPosition;
		if (!m_OrderPlanner.TryResolveSlotTargetPosition(
			slot,
			slot.GetTargetBase(),
			targetPosition))
		{
			safetyReason = "NO_CONFIRMED_SAFETY_BLOCK";
			return true;
		}
		vector mobOrigin = mainBase.GetOwner().GetOrigin();
		array<vector> reservedDestinations = {};
		array<AIAgent> agents = {};
		group.GetAgents(agents);
		BaseWorld world = GetGame().GetWorld();
		float hiddenRadiusMeters = m_Stage3Config.GetHiddenRecoveryPlayerRadiusMeters();
		foreach (AIAgent agent : agents)
		{
			IEntity member;
			if (agent)
				member = agent.GetControlledEntity();
			if (!member || agent.GetParentGroup() != group ||
				vector.DistanceXZ(member.GetOrigin(), mobOrigin) > STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
			{
				continue;
			}
			vector destination;
			if (!TryFindDistinctMobEgressDestination(
				world,
				member.GetOrigin(),
				targetPosition,
				mobOrigin,
				reservedDestinations,
				destination))
			{
				safetyReason = "NO_CONFIRMED_SAFETY_BLOCK";
				return true;
			}
			float memberNearestPlayerMeters;
			string fenceReason;
			if (!m_HiddenRecoveryWatchdog.CanApplyHiddenRecovery(
				member.GetOrigin(),
				destination,
				hiddenRadiusMeters,
				memberNearestPlayerMeters,
				fenceReason))
			{
				nearestPlayerMeters = memberNearestPlayerMeters;
				safetyReason = "PLAYER_FENCE";
				return false;
			}
			if (memberNearestPlayerMeters >= 0 &&
				(nearestPlayerMeters < 0 || memberNearestPlayerMeters < nearestPlayerMeters))
			{
				nearestPlayerMeters = memberNearestPlayerMeters;
			}
			reservedDestinations.Insert(destination);
		}
		return true;
	}

	protected void ReportMobEgressSafetyHeartbeat(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		float distanceToMobMeters,
		int motionAgeMs,
		string observation)
	{
		if (!slot || !faction ||
			!slot.ShouldReportMobEgressSafetyHeartbeat(HEARTBEAT_INTERVAL_MS))
		{
			return;
		}
		AICF_Stage35Diagnostics.Info(
			"MOB_EGRESS_BLOCKED_BY_SAFETY",
			string.Format(
				"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 assignment_revision=%6 state=EGRESS_BLOCKED_BY_SAFETY blocker=%7 blocked_ms=%8",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				slot.GetMobEgressSafetyBlockReason(),
				slot.GetMobEgressSafetyBlockedAgeMs()) + string.Format(
				" distance_to_mob_m=%1 motion_age_ms=%2 observation=%3 hard_deadline=PAUSED acceptance_failure=0 next_action=WAIT_SAFETY_CLEARANCE",
				distanceToMobMeters,
				motionAgeMs,
				observation));
	}

	protected bool IsWaypointBoundToGroup(SCR_AIGroup group, AIWaypoint waypoint)
	{
		if (!group || !waypoint)
			return false;

		array<AIWaypoint> waypointQueue = {};
		group.GetWaypoints(waypointQueue);
		return waypointQueue.Contains(waypoint);
	}

	protected string ResolveAllowedIdleReason(
		AICF_GroupSlot slot,
		SCR_CampaignMilitaryBaseComponent mainBase,
		bool vehicleLifecycle,
		bool safeVehicleSpawnWait)
	{
		if (HasIndependentInfantryTask(slot))
			return "INDEPENDENT_INFANTRY_TASK";
		if (slot && slot.IsAwaitingPlayerCommand())
			return "AWAITING_PLAYER_COMMAND";
		if (slot && slot.IsTemporaryRouteReplanHold())
			return "TEMPORARY_ROUTE_REPLAN_HOLD";
		if (slot && slot.IsPersistentStuckFieldHold() && IsWaypointBoundToGroup(slot.GetGroup(), slot.GetWaypoint()))
			return "PERSISTENT_STUCK_FIELD_HOLD";
		if (AICF_PlayerMobHoldPolicy.IsReachedCurrentHold(slot, mainBase, STUCK_WATCHDOG_IGNORE_RADIUS_METERS))
			return "PLAYER_POSITION_HOLD_AT_MOB";
		if (slot && slot.GetDecisionAuthority() == AICF_EStrategicDecisionAuthority.AI_COMMANDER &&
			slot.GetOperationalPosture() == "AREA_SECURITY" && slot.GetTargetBase() == mainBase &&
			IsWaypointBoundToGroup(slot.GetGroup(), slot.GetWaypoint()))
			return "HQ_AREA_SECURITY";
		if (slot && slot.GetRole() == AICF_EGroupRole.DEFEND && slot.GetTargetBase() == mainBase)
			return "HQ_DEFENSE";
		if (slot && slot.GetRole() == AICF_EGroupRole.RESERVE && slot.GetTargetBase() == mainBase)
			return "HQ_RESERVE";
		if (safeVehicleSpawnWait)
			return "SAFE_VEHICLE_SPAWN_WAIT";
		if (vehicleLifecycle)
			return "BOUNDED_VEHICLE_LIFECYCLE";
		return "NONE";
	}

	protected bool IsBoundedVehicleLifecycle(AICF_VehicleSlotView vehicleView)
	{
		if (vehicleView && vehicleView.IsControllingMovement() && vehicleView.HasNativeCombatTask())
			return true;
		return vehicleView && vehicleView.IsControllingMovement() &&
			(vehicleView.HasExecutableVehicleTask() || vehicleView.IsPresetDestinationWait());
	}

	protected bool IsSafeVehicleSpawnWait(AICF_VehicleSlotView vehicleView)
	{
		return vehicleView && vehicleView.IsSafeSpawnWait();
	}

	// Returns true when this pass changed base ownership and invalidated the graph.
	protected bool RevalidateFactionOrders(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		string reason,
		AICF_AICommander aiCommander = null)
	{
		if (!factionState || !faction)
			return false;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && (slot.IsRecruitingInfantry() || slot.IsResupplyingEquipment()))
				continue;
			if (!slot || !slot.IsCombatReady())
				continue;
			// ReliabilityTick owns completion of the temporary HQ retreat. Its durable
			// player/AI intent is revalidated only after ClearLoneSurvivorRetreat(), so
			// the runtime HQ target cannot invalidate the saved operational objective.
			if (slot.IsLoneSurvivorRetreat())
				continue;
			bool vehicleControlled = m_VehicleCoordinator &&
				m_VehicleCoordinator.IsControllingMovement(slot);
			bool vehicleRestorePending = m_VehicleCoordinator &&
				m_VehicleCoordinator.IsRestorePending(slot);
			if (vehicleControlled || vehicleRestorePending)
			{
				bool waypointSuspendedByVehicle =
					m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
				bool vehicleOrderChanged;
				if (aiCommander)
				{
					vehicleOrderChanged = aiCommander.ReconcileStrategicOrder(
						slot,
						reason,
						m_Config.GetRoleMinimumDwellMs(),
						m_Config.GetCommanderIntervalMs(),
						waypointSuspendedByVehicle);
				}
				else
				{
					vehicleOrderChanged = m_OrderPlanner.ReconcileStrategicOrder(
						slot,
						faction,
						m_ObjectiveGraph,
						m_TargetSelector,
						reason,
						m_Config.GetRoleMinimumDwellMs(),
						m_Config.GetCommanderIntervalMs(),
						waypointSuspendedByVehicle);
				}
				if (vehicleOrderChanged && vehicleControlled)
				{
					m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
						slot,
						faction,
						reason,
						m_iStrategicBaseRevision);
				}
				continue;
			}
			// ReliabilityTick owns the bounded hold and its full-replan transition.
			// CommanderTick must not reinterpret the temporary Defend waypoint as an
			// invalid ATTACK/relay order before that transition becomes due.
			if (slot.GetRouteRecoveryEpisode().IsBlocked(slot) || slot.IsTemporaryRouteReplanHold())
				continue;
			// CommanderTick may observe the candidate between reliability polls, but
			// only ReliabilityTick is allowed to confirm or reject its stability.
			if (slot.HasPendingOrderRecovery())
				continue;
			if (slot.IsPersistentStuckFieldHold())
			{
				if (m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction))
					continue;

				ResumePersistentStuckFieldHold(
					slot,
					faction,
					"STRATEGIC_TARGET_INVALIDATED");
			}

			// The stock CaptureRelay smart-action waypoint reaches Signal Hill in the
			// dedicated Conflict runtime, but can finish without invoking its user
			// action. Preserve the stock radio eligibility rules and complete that
			// authority operation only after a living managed agent has really arrived.
			if (TryCaptureArrivedRelay(slot, faction))
				return true;
			if (HasIndependentInfantryTask(slot))
				continue;

			string failureReason = m_OrderPlanner.GetOrderFailureReason(slot, faction);
			if (failureReason.IsEmpty())
			{
				if (aiCommander)
				{
					aiCommander.ReconcileStrategicOrder(
						slot,
						reason,
						m_Config.GetRoleMinimumDwellMs(),
						m_Config.GetCommanderIntervalMs());
				}
				else
				{
					m_OrderPlanner.ReconcileStrategicOrder(
						slot,
						faction,
						m_ObjectiveGraph,
						m_TargetSelector,
						reason,
						m_Config.GetRoleMinimumDwellMs(),
						m_Config.GetCommanderIntervalMs());
				}
				continue;
			}

			if (failureReason != "TARGET_INVALID")
			{
				TryRecoverOrder(factionState, slot, faction, failureReason);
				continue;
			}

			SCR_CampaignMilitaryBaseComponent oldTarget = slot.GetTargetBase();
			SCR_CampaignMilitaryBaseComponent excludedTarget;
			if (oldTarget && oldTarget.GetFaction() == faction)
				excludedTarget = oldTarget;
			if (aiCommander)
				aiCommander.AssignOrder(slot, reason, excludedTarget);
			else
				m_OrderPlanner.AssignOrder(
					slot,
					faction,
					m_ObjectiveGraph,
					m_TargetSelector,
					reason,
					excludedTarget);
		}

		return false;
	}

	protected void ReliabilityTick()
	{
		if (m_bStopped || !m_Campaign || !m_Campaign.IsRunning())
			return;

		TryInjectTestOrderLoss();
		AuditLifecycleInvariants();
		if (m_bGraphRebuildNeeded || m_bReplanScheduled)
			return;

		ProcessFactionReliability(m_USState, m_USFaction);
		ProcessFactionReliability(m_USSRState, m_USSRFaction);
	}

	protected void TryInjectTestOrderLoss()
	{
		if (m_bTestOrderDropInjected || !m_bRosterReady || !m_Stage2Config.HasTestDropOrder() ||
			AICF_Stage1Diagnostics.GetElapsedMs() < m_Stage2Config.GetTestDropOrderAtMs())
		{
			return;
		}

		AICF_FactionState factionState = m_USState;
		if (m_Stage2Config.GetTestDropOrderFaction() == "USSR")
			factionState = m_USSRState;
		if (!factionState)
			return;

		AICF_GroupSlot slot = factionState.GetSlot(m_Stage2Config.GetTestDropOrderSlot());
		if (!slot || !slot.IsCombatReady() || !slot.GetWaypoint())
			return;
		if (m_VehicleCoordinator &&
			(m_VehicleCoordinator.IsControllingMovement(slot) ||
			m_VehicleCoordinator.IsRestorePending(slot)))
			return;

		string oldTarget = AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase());
		m_OrderPlanner.ClearOrder(slot);
		m_bTestOrderDropInjected = true;
		AICF_Stage2Diagnostics.Warning(
			"TEST_ORDER_DROPPED",
			string.Format(
				"faction=%1 slot=%2 old_target=%3",
				m_Stage2Config.GetTestDropOrderFaction(),
				m_Stage2Config.GetTestDropOrderSlot(),
				oldTarget));
	}

	protected void ProcessFactionReliability(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction)
	{
		if (!factionState || !faction)
			return;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && (slot.IsRecruitingInfantry() || slot.IsResupplyingEquipment()))
				continue;
			if (!slot || !slot.IsCombatReady())
				continue;
			bool vehicleOwnsMovementOrRestore = m_VehicleCoordinator &&
				(m_VehicleCoordinator.IsControllingMovement(slot) ||
				m_VehicleCoordinator.IsRestorePending(slot));
			if (vehicleOwnsMovementOrRestore)
				continue;
			if (HasIndependentInfantryTask(slot))
			{
				TryCaptureArrivedRelay(slot, faction);
				continue;
			}

			if (ProcessRouteRecoveryEpisode(slot, faction))
				continue;

			if (slot.HasPendingOrderRecovery())
			{
				// A relay capture by this exact group/target/revision is stronger terminal
				// evidence than the generic waypoint durability window. Account it before
				// OnBaseFactionChanged schedules a graph replan that supersedes the waypoint.
				if (TryConfirmPendingOrderRecoveryByRelayCapture(slot, faction))
					continue;
				ProcessPendingOrderRecovery(factionState, slot, faction);
				continue;
			}
			if (slot.IsAwaitingPlayerCommand())
			{
				if (!m_OrderPlanner.IsOrderValid(slot, faction))
				{
					m_OrderPlanner.AssignSystemHold(
						slot,
						faction,
						"SYSTEM_HOLD_RELIABILITY_REPAIR");
				}
				continue;
			}
			if (TryCompleteLoneSurvivorRetreat(slot, faction))
				continue;
			if (slot.IsTemporaryRouteReplanHold())
			{
				if (slot.IsTemporaryRouteReplanHoldDue(FALSE_COMPLETION_REPLAN_HOLD_MS))
					ResumeAfterFalseCompletionHold(slot, faction);
				continue;
			}
			// Relay waypoints complete through a stock smart action. Keep the existing
			// authority fallback active in the more frequent reliability pass as well.
			if (TryCaptureArrivedRelay(slot, faction))
				continue;

			// Long-range ATTACK travel is a durable Move order. Only after the
			// group reaches the local objective envelope may the planner start the
			// timed SearchAndDestroy activity.
			if (m_OrderPlanner.TryAdvanceStuckRoute(slot, faction))
				continue;
			m_OrderPlanner.PromoteAttackToObjectiveAction(
				slot,
				faction,
				"OBJECTIVE_RADIUS_ENTERED");
			if (slot.IsPersistentStuckFieldHold())
			{
				if (TryReviewPersistentStuckHold(slot, faction))
					continue;
				if (m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction))
					continue;
				ResumePersistentStuckFieldHold(
					slot,
					faction,
					"STRATEGIC_TARGET_INVALIDATED");
			}

			string failureReason = m_OrderPlanner.GetOrderFailureReason(slot, faction);
			if (!failureReason.IsEmpty())
			{
				if (TryHoldCompletedOrderAtObjective(slot, faction, failureReason))
					continue;

				TryRecoverOrder(factionState, slot, faction, failureReason);
				continue;
			}

			MonitorGroupProgress(factionState, slot, faction);
		}
	}

	protected bool TryHoldCompletedOrderAtObjective(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string failureReason)
	{
		// A completed S&D/defend waypoint is expected while the group is fighting or
		// seizing the assigned base. Reissuing it every reliability tick interrupts
		// that activity and produces recovery churn.
		if (failureReason != "WAYPOINT_NOT_CURRENT" || !slot || !faction)
			return false;

		SCR_AIGroup group = slot.GetGroup();
		SCR_CampaignMilitaryBaseComponent target = slot.GetTargetBase();
		AIWaypoint waypoint = slot.GetWaypoint();
		if (!group || !slot.HasStrategicDestination() || !waypoint)
			return false;

		IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
		if (!leader)
			return false;
		vector targetPosition;
		if (!m_OrderPlanner.TryResolveSlotTargetPosition(slot, target, targetPosition))
			return false;
		float distanceMeters = Math.Sqrt(vector.DistanceSqXZ(
			leader.GetOrigin(),
			targetPosition));
		if (slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
		{
			if (distanceMeters > POINT_DESTINATION_RADIUS_METERS)
				return false;
			return RefreshCompletedPointHold(slot, faction, distanceMeters);
		}
		if (!target || !target.GetOwner() || !target.IsInitialized())
			return false;

		if (slot.IsLoneSurvivorRetreat())
		{
			if (target != faction.GetMainBase() || target.GetFaction() != faction)
				return false;
		}
		else if (slot.GetRole() == AICF_EGroupRole.ATTACK)
		{
			if (target.GetFaction() == faction || !target.IsValidTarget(faction))
				return false;
		}
		else if (target.GetFaction() != faction)
		{
			return false;
		}

		if (distanceMeters > STUCK_WATCHDOG_IGNORE_RADIUS_METERS)
		{
			slot.ClearObjectiveHold();
			return false;
		}

		slot.BeginObjectiveHold(target);
		int holdElapsedMs = slot.GetObjectiveHoldElapsedMs();
		if (holdElapsedMs >= m_Stage2Config.GetObjectiveHoldTimeoutMs())
		{
			AICF_Stage2Diagnostics.Warning(
				"OBJECTIVE_HOLD_EXPIRED",
				string.Format(
					"faction=%1 slot=%2 target=%3 distance_m=%4 hold_ms=%5 action=REBUILD_ORDER",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					AICF_Stage1Diagnostics.BaseKey(target),
					distanceMeters,
					holdElapsedMs));
			slot.ClearObjectiveHold();
			return false;
		}

		bool confirmedPendingStuckRecovery = slot.HasPendingStuckRecoveryEvidence();
		// Reaching the resolved strategic endpoint closes the route-recovery episode.
		// Keep this after the target/faction/distance proof so a false completion of
		// an intermediate leg cannot clear its assignment-scoped endpoint history.
		slot.ResetFalseCompletionRecovery();
		slot.ConfirmAtObjective(target, distanceMeters);
		if (confirmedPendingStuckRecovery)
			m_iStuckRecoveries++;
		if (slot.MarkObjectiveHoldReported())
		{
			AICF_Stage2Diagnostics.Info(
				"ORDER_RECOVERY_SUPPRESSED",
				string.Format(
					"faction=%1 slot=%2 role=%3 target=%4 distance_m=%5 state=AT_OBJECTIVE timeout_ms=%6",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
					AICF_Stage1Diagnostics.BaseKey(target),
					distanceMeters,
					m_Stage2Config.GetObjectiveHoldTimeoutMs()));
		}

		return true;
	}

	protected bool RefreshCompletedPointHold(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		float distanceMeters)
	{
		if (!slot || !faction ||
			slot.GetTargetKind() != AICF_EOrderTargetKind.POSITION)
			return false;
		slot.ResetFalseCompletionRecovery();
		slot.ConfirmAtCurrentDestination(distanceMeters);
		return m_OrderPlanner.RebuildCurrentOrder(
			slot,
			faction,
			"POINT_HOLD_REFRESH");
	}

	protected bool TryCompleteLoneSurvivorRetreat(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction)
	{
		if (!slot || !faction || !slot.IsLoneSurvivorRetreat() ||
			AICF_GroupRuntime.CountAliveAgents(slot.GetGroup()) != 1)
		{
			return false;
		}
		IEntity survivor = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
		vector retreatPosition;
		if (!survivor || !m_OrderPlanner.TryResolveSlotTargetPosition(
			slot,
			slot.GetTargetBase(),
			retreatPosition))
		{
			return false;
		}
		float distanceMeters = Math.Sqrt(vector.DistanceSqXZ(
			survivor.GetOrigin(),
			retreatPosition));
		if (distanceMeters > LONE_SURVIVOR_RETREAT_ARRIVAL_METERS)
			return false;

		SCR_CampaignMilitaryBaseComponent retreatBase = slot.GetTargetBase();
		if (slot.HasPendingOrderRecovery())
			SupersedePendingOrderRecovery(slot, faction, "LONE_SURVIVOR_RETREAT_ARRIVED");
		slot.ClearLoneSurvivorRetreat();
		slot.ResetFalseCompletionRecovery();
		bool operationalRestored = AssignFactionStrategicOrder(
			slot,
			faction,
			"LONE_SURVIVOR_RETREAT_COMPLETE",
			retreatBase);
		if (!operationalRestored)
		{
			operationalRestored = m_OrderPlanner.AssignLoneSurvivorRetreat(
				slot,
				faction,
				"LONE_SURVIVOR_RETREAT_WAIT_REPLAN");
		}
		AICF_Stage35Diagnostics.Info(
			"LONE_SURVIVOR_RETREAT_COMPLETED",
			string.Format(
				"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 distance_m=%6 retreat_base=%7 alive=1 operational_restored=%8",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				distanceMeters,
				AICF_Stage1Diagnostics.BaseKey(retreatBase),
				operationalRestored));
		return true;
	}

	protected void ResumeAfterFalseCompletionHold(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction)
	{
		if (!slot || !faction || !slot.IsTemporaryRouteReplanHold())
			return;
		SCR_CampaignMilitaryBaseComponent failedTarget = slot.GetTargetBase();
		vector holdAnchor = slot.GetTemporaryRouteReplanAnchor();
		int holdAgeMs = slot.GetTemporaryRouteReplanHoldAgeMs();
		if (slot.HasPendingOrderRecovery())
		{
			SupersedePendingOrderRecovery(
				slot,
				faction,
				"FALSE_COMPLETION_FULL_REPLAN");
		}
		slot.ClearTemporaryRouteReplanHold();
		slot.ResetFalseCompletionRecovery();
		bool replanned = AssignFactionStrategicOrder(
			slot,
			faction,
			"FALSE_COMPLETION_FULL_REPLAN",
			failedTarget);
		if (!replanned && !slot.IsRouteTargetDeferred(failedTarget))
			replanned = m_OrderPlanner.RebuildCurrentOrder(
				slot,
				faction,
				"FALSE_COMPLETION_ROUTE_REBUILD");
		if (!replanned)
			slot.BeginTemporaryRouteReplanHold(holdAnchor);
		AICF_Stage2Diagnostics.Info(
			"FALSE_COMPLETION_ROUTE_REPLAN",
			string.Format(
				"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 failed_target=%6 hold_ms=%7 replanned=%8",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				AICF_Stage1Diagnostics.BaseKey(failedTarget),
				holdAgeMs,
				replanned) + string.Format(" episode_age_ms=%1 movement_confirmation=PENDING", slot.GetRouteRecoveryEpisode().GetAgeMs()));
	}

	protected bool TryReviewPersistentStuckHold(AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		if (!Replication.IsServer() || m_bGraphRebuildNeeded || m_bReplanScheduled ||
			!slot.ConsumePersistentStuckReview())
			return false;
		AICF_RouteRecoveryEpisode episode = slot.GetRouteRecoveryEpisode();
		if (episode.IsBlocked(slot))
		{
			if (!episode.RearmAfterBoundedHold(slot))
				return false;
			AICF_Stage2Diagnostics.Info("ROUTE_RECOVERY_EPISODE_FINISHED", string.Format(
				"faction=%1 numeric_slot=%2 group_generation=%3 outcome=BOUNDED_REVIEW episode_age_ms=%4 movement_confirmation=NONE",
				faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), episode.GetAgeMs()));
		}
		ResumePersistentStuckFieldHold(slot, faction, "BOUNDED_REVIEW_DUE");
		if (!AssignFactionStrategicOrder(slot, faction, "PERSISTENT_STUCK_REVIEW", slot.GetTargetBase()))
		{
			IEntity reviewLeader = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
			bool held = reviewLeader && m_OrderPlanner.HoldPositionForPersistentStuck(slot, faction, slot.GetTargetBase(), reviewLeader.GetOrigin());
			AICF_Stage2Diagnostics.Warning("GROUP_STUCK_REVIEW_DEFERRED",
				string.Format("faction=%1 slot=%2 held=%3 reason=PLANNER_REJECTED", faction.GetFactionKey(), slot.GetSlotId(), held));
		}
		return true;
	}

	// Общий episode проверяется до pending verification; его terminal hold тоже
	// обслуживает bounded review, иначе ранний return поглощает таймер навсегда.
	protected bool ProcessRouteRecoveryEpisode(AICF_GroupSlot slot, SCR_CampaignFaction faction, bool assignAfterContextChange = true)
	{
		AICF_RouteRecoveryEpisode episode = slot.GetRouteRecoveryEpisode();
		string outcome = episode.Observe(slot, m_ObjectiveGraph.GetRevision());
		if (outcome.IsEmpty())
			return false;
		if (outcome == "EXHAUSTED")
		{
			if (assignAfterContextChange && TryReviewPersistentStuckHold(slot, faction))
				return true;
			if (episode.TakeHoldAttempt())
			{
				if (slot.HasPendingOrderRecovery())
					SupersedePendingOrderRecovery(slot, faction, "ROUTE_RECOVERY_EXHAUSTED");
				IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
				bool held = leader && m_OrderPlanner.HoldPositionForPersistentStuck(slot, faction, slot.GetTargetBase(), leader.GetOrigin());
				slot.ClearTemporaryRouteReplanHold();
				AICF_Stage2Diagnostics.Warning("ROUTE_RECOVERY_EXHAUSTED", string.Format(
					"faction=%1 numeric_slot=%2 group_generation=%3 episode_age_ms=%4 hold_committed=%5 movement_confirmation=NONE auto_retry=BOUNDED",
					faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), episode.GetAgeMs(), held));
			}
			return true;
		}
		AICF_Stage2Diagnostics.Info("ROUTE_RECOVERY_EPISODE_FINISHED", string.Format(
			"faction=%1 numeric_slot=%2 group_generation=%3 outcome=%4 episode_age_ms=%5",
			faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), outcome, episode.GetAgeMs()));
		if (outcome == "CONTEXT_CHANGED" && slot.IsPersistentStuckFieldHold())
		{
			ResumePersistentStuckFieldHold(slot, faction, "ROUTE_AVAILABILITY_CHANGED");
			if (assignAfterContextChange)
				AssignFactionStrategicOrder(slot, faction, "ROUTE_AVAILABILITY_CHANGED");
		}
		return false;
	}

	protected bool TryConfirmPendingOrderRecoveryByRelayCapture(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction)
	{
		if (!slot || !faction || !slot.HasPendingOrderRecovery() ||
			slot.GetRole() != AICF_EGroupRole.ATTACK ||
			!slot.IsPendingOrderRecoveryContextCurrent())
		{
			return false;
		}

		SCR_AIGroup expectedGroup = slot.GetPendingOrderRecoveryGroup();
		SCR_CampaignMilitaryBaseComponent expectedTarget =
			slot.GetPendingOrderRecoveryTargetBase();
		AIWaypoint expectedWaypoint = slot.GetPendingOrderRecoveryWaypoint();
		int expectedAssignmentRevision =
			slot.GetPendingOrderRecoveryAssignmentRevision();
		int expectedGroupGeneration =
			slot.GetPendingOrderRecoveryGroupGeneration();
		if (!expectedTarget || expectedTarget.GetType() != SCR_ECampaignBaseType.RELAY ||
			!SCR_SmartActionWaypoint.Cast(expectedWaypoint))
		{
			return false;
		}

		if (!TryCaptureArrivedRelay(slot, faction))
			return false;

		bool exactProof = slot.HasPendingOrderRecovery() &&
			slot.GetGroup() == expectedGroup &&
			slot.GetTargetBase() == expectedTarget &&
			slot.GetWaypoint() == expectedWaypoint &&
			slot.GetSpawnGeneration() == expectedGroupGeneration &&
			slot.GetStrategicAssignmentRevision() == expectedAssignmentRevision &&
			expectedTarget.GetFaction() == faction;
		if (!exactProof)
		{
			AICF_Stage2Diagnostics.Warning(
				"ORDER_RECOVERY_RELAY_CAPTURE_PROOF_REJECTED",
				string.Format(
					"faction=%1 slot=%2 target=%3 expected_revision=%4 current_revision=%5 expected_generation=%6 current_generation=%7 action=SUPERSEDE",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					AICF_Stage1Diagnostics.BaseKey(expectedTarget),
					expectedAssignmentRevision,
					slot.GetStrategicAssignmentRevision(),
					expectedGroupGeneration,
					slot.GetSpawnGeneration()));
			SupersedePendingOrderRecovery(
				slot,
				faction,
				"RELAY_CAPTURE_EXACT_PROOF_REJECTED");
			return true;
		}

		bool countsAsReliabilityRepair =
			slot.PendingOrderRecoveryCountsAsReliabilityAttempt();
		bool alreadyCountsAsStuck = slot.PendingOrderRecoveryCountsAsStuckRecovery();
		int attemptId = slot.GetPendingOrderRecoveryReliabilityAttemptId();
		int candidateMs = slot.GetPendingOrderRecoveryElapsedMs();
		string originalCause = slot.GetPendingOrderRecoveryCause();
		string completionEvent = "ORDER_BINDING_STABLE";
		if (countsAsReliabilityRepair)
		{
			RecordPendingOrderRepairTerminal(
				slot,
				faction,
				"CONFIRMED",
				"TARGET_COMPLETED",
				"RELAY_CAPTURED_BY_AI");
			completionEvent = "ORDER_RECOVERED";
		}
		else if (!alreadyCountsAsStuck)
		{
			m_iOrderBindingVerifications++;
		}

		AICF_Stage2Diagnostics.Info(
			completionEvent,
			string.Format(
				"faction=%1 slot=%2 cause=%3 target=%4 waypoint=%5 attempt_id=%6 verification_kind=%7 confirmation_basis=RELAY_CAPTURED_BY_AI",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				originalCause,
				AICF_Stage1Diagnostics.BaseKey(expectedTarget),
				expectedWaypoint.GetID(),
				attemptId,
				DescribePendingOrderVerificationKind(
					countsAsReliabilityRepair,
					alreadyCountsAsStuck)) + string.Format(
				" candidate_ms=%1 assignment_revision=%2 group_generation=%3 exact_target_revision_proof=1",
				candidateMs,
				expectedAssignmentRevision,
				expectedGroupGeneration));
		slot.ResetFalseCompletionRecovery();
		slot.ClearPendingOrderRecovery();
		return true;
	}

	// Завершённый POINT waypoint заменяется новым hold до durability proof.
	// Проверка только читает точный pending candidate: replacement не должен
	// стереть его accounting receipt или подтвердить ещё не проверенный hold.
	protected bool TryResolveCompletedPointRepairReplacement(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		int attemptId,
		out float distanceMeters)
	{
		distanceMeters = -1.0;
		if (!Replication.IsServer() || !slot || !faction || attemptId <= 0)
			return false;
		if (!slot.HasPendingOrderRecovery() ||
			!slot.PendingOrderRecoveryCountsAsReliabilityAttempt() ||
			slot.GetPendingOrderRecoveryReliabilityAttemptId() != attemptId)
		{
			return false;
		}
		if (!slot.IsPendingOrderRecoveryContextCurrent() ||
			slot.GetTargetKind() != AICF_EOrderTargetKind.POSITION)
		{
			return false;
		}

		SCR_AIGroup group = slot.GetPendingOrderRecoveryGroup();
		AIWaypoint waypoint = slot.GetPendingOrderRecoveryWaypoint();
		if (!group || group.GetFaction() != faction || !waypoint ||
			slot.GetOwnedWaypointTerminalOutcome(waypoint) != "GROUP_CALLBACK_COMPLETED")
		{
			return false;
		}

		EntityID groupId = group.GetID();
		EntityID waypointId = waypoint.GetID();
		int generation = slot.GetSpawnGeneration();
		int assignmentRevision = slot.GetStrategicAssignmentRevision();
		int intentRevision = slot.GetStrategicIntentRevision();
		vector targetPosition = slot.GetTargetPosition();
		IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
		if (!leader)
			return false;
		distanceMeters = Math.Sqrt(vector.DistanceSqXZ(leader.GetOrigin(), targetPosition));
		if (distanceMeters > POINT_DESTINATION_RADIUS_METERS)
			return false;

		bool pendingCurrent = slot.HasPendingOrderRecovery() &&
			slot.PendingOrderRecoveryCountsAsReliabilityAttempt() &&
			slot.GetPendingOrderRecoveryReliabilityAttemptId() == attemptId &&
			slot.IsPendingOrderRecoveryContextCurrent();
		if (!pendingCurrent)
			return false;
		bool groupCurrent =
			slot.GetGroup() == group && group.GetID() == groupId &&
			group.GetFaction() == faction;
		if (!groupCurrent)
			return false;
		bool waypointCurrent = slot.GetWaypoint() == waypoint &&
			waypoint.GetID() == waypointId && slot.GetSpawnGeneration() == generation;
		if (!waypointCurrent)
			return false;
		bool strategicCurrent =
			slot.GetStrategicAssignmentRevision() == assignmentRevision &&
			slot.GetStrategicIntentRevision() == intentRevision &&
			slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION &&
			slot.GetTargetPosition() == targetPosition;
		if (!strategicCurrent)
			return false;
		bool completedAtLeader =
			slot.GetOwnedWaypointTerminalOutcome(waypoint) == "GROUP_CALLBACK_COMPLETED" &&
			AICF_GroupRuntime.ResolveAliveLeader(group) == leader;
		if (!completedAtLeader)
			return false;
		return vector.DistanceSqXZ(leader.GetOrigin(), targetPosition) <=
			POINT_DESTINATION_RADIUS_METERS * POINT_DESTINATION_RADIUS_METERS;
	}

	protected void ProcessPendingOrderRecovery(
		AICF_FactionState factionState,
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction)
	{
		if (!factionState || !slot || !faction || !slot.HasPendingOrderRecovery())
			return;

		bool countsAsReliabilityRepair =
			slot.PendingOrderRecoveryCountsAsReliabilityAttempt();
		bool alreadyCountsAsStuck = slot.PendingOrderRecoveryCountsAsStuckRecovery();
		int repairAttemptId = slot.GetPendingOrderRecoveryReliabilityAttemptId();
		if (!slot.IsPendingOrderRecoveryContextCurrent())
		{
			RecordPendingOrderVerificationFailure(
				slot,
				faction,
				"CONTEXT_SUPERSEDED");
			AICF_Stage2Diagnostics.Warning(
				"ORDER_BINDING_VERIFICATION_ABORTED",
				string.Format(
					"faction=%1 slot=%2 reason=CONTEXT_SUPERSEDED verification_kind=%3 attempt_id=%4",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					DescribePendingOrderVerificationKind(
						countsAsReliabilityRepair,
						alreadyCountsAsStuck),
					repairAttemptId));
			slot.ClearPendingOrderRecovery();
			if (countsAsReliabilityRepair)
			{
				ApplyOrderReliabilityRepairBudgetFallback(
					factionState,
					slot,
					faction,
					"CONTEXT_SUPERSEDED");
			}
			return;
		}

		SCR_AIGroup group = slot.GetPendingOrderRecoveryGroup();
		SCR_CampaignMilitaryBaseComponent target = slot.GetPendingOrderRecoveryTargetBase();
		AIWaypoint expectedWaypoint = slot.GetPendingOrderRecoveryWaypoint();
		string originalCause = slot.GetPendingOrderRecoveryCause();
		int lifetimeMs = slot.GetPendingOrderRecoveryElapsedMs();
		string terminalOutcome = slot.GetOwnedWaypointTerminalOutcome(expectedWaypoint);
		string terminalOutcomeDetails = terminalOutcome;
		if (terminalOutcomeDetails.IsEmpty())
			terminalOutcomeDetails = "NONE";
		int terminalAgeMs = slot.GetOwnedWaypointTerminalAgeMs(expectedWaypoint);
		string terminalProvenance = "UNOBSERVED";
		if (!terminalOutcome.IsEmpty())
			terminalProvenance = "GROUP_CALLBACK";
		string failureReason = m_OrderPlanner.GetOrderFailureReason(slot, faction);
		if (failureReason == "TARGET_INVALID")
		{
			RecordPendingOrderVerificationFailure(
				slot,
				faction,
				"TARGET_INVALID");
			AICF_Stage2Diagnostics.Warning(
				"ORDER_BINDING_VERIFICATION_ABORTED",
				string.Format(
					"faction=%1 slot=%2 reason=TARGET_INVALID verification_kind=%3 candidate_ms=%4 attempt_id=%5",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					DescribePendingOrderVerificationKind(
						countsAsReliabilityRepair,
						alreadyCountsAsStuck),
					lifetimeMs,
					repairAttemptId));
			slot.ClearPendingOrderRecovery();
			if (countsAsReliabilityRepair)
			{
				ApplyOrderReliabilityRepairBudgetFallback(
					factionState,
					slot,
					faction,
					"TARGET_INVALID");
			}
			return;
		}

		AIWaypoint currentWaypoint = group.GetCurrentWaypoint();
		array<AIWaypoint> waypointQueue = {};
		int queueCount = group.GetWaypoints(waypointQueue);
		bool trackedInQueue = waypointQueue.Contains(expectedWaypoint);
		if (failureReason.IsEmpty() && currentWaypoint == expectedWaypoint && trackedInQueue)
		{
			int stablePolls = slot.RecordPendingOrderRecoveryStablePoll();
			int stableMs = slot.GetPendingOrderRecoveryStableElapsedMs();
			int requiredStableMs = m_Stage2Config.GetReliabilityIntervalMs() * ORDER_RECOVERY_STABLE_INTERVALS;
			if (requiredStableMs < ORDER_RECOVERY_MIN_STABLE_MS)
				requiredStableMs = ORDER_RECOVERY_MIN_STABLE_MS;
			int requiredStablePolls = ORDER_RECOVERY_STABLE_POLLS + ORDER_RECOVERY_INITIAL_STABLE_OBSERVATION;
			bool minimumPollsSatisfied = !(stablePolls < ORDER_RECOVERY_STABLE_POLLS +
				ORDER_RECOVERY_INITIAL_STABLE_OBSERVATION);
			bool durabilitySatisfied = minimumPollsSatisfied && stableMs >= requiredStableMs;

			// Keep candidate telemetry useful without producing another per-poll churn:
			// report the first observation, the poll threshold, and final durability.
			if (stablePolls == 1 || stablePolls == requiredStablePolls || durabilitySatisfied)
			{
				string stabilityDetails = string.Format(
					"faction=%1 slot=%2 role=%3 target=%4 waypoint=%5 stable_polls=%6 required_polls=%7 stable_ms=%8",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
					AICF_Stage1Diagnostics.BaseKey(target),
					expectedWaypoint.GetID(),
					stablePolls,
					requiredStablePolls,
					stableMs);
				stabilityDetails += string.Format(
					" required_stable_ms=%1 candidate_ms=%2 tracked_in_queue=%3 queue_count=%4 durable=%5 state=DURABILITY_SAMPLE verification_kind=%6 attempt_id=%7",
					requiredStableMs,
					lifetimeMs,
					trackedInQueue,
					queueCount,
					durabilitySatisfied,
					DescribePendingOrderVerificationKind(
						countsAsReliabilityRepair,
						alreadyCountsAsStuck),
					repairAttemptId);
				AICF_Stage2Diagnostics.Info("ORDER_RECOVERY_STABILITY", stabilityDetails);
			}

			if (!durabilitySatisfied)
				return;

			string confirmedWaypointId = string.Format("%1", expectedWaypoint.GetID());
			string verificationKind = DescribePendingOrderVerificationKind(
				countsAsReliabilityRepair,
				alreadyCountsAsStuck);
			string confirmationEvent = "ORDER_BINDING_STABLE";
			if (countsAsReliabilityRepair)
			{
				RecordPendingOrderRepairTerminal(
					slot,
					faction,
					"CONFIRMED",
					"DURABILITY_CONFIRMED",
					"DURABILITY_WINDOW");
				confirmationEvent = "ORDER_RECOVERED";
			}
			else if (!alreadyCountsAsStuck)
			{
				m_iOrderBindingVerifications++;
			}
			string recoveredDetails = string.Format(
				"faction=%1 slot=%2 role=%3 cause=%4 target=%5 waypoint=%6 stable_polls=%7 stable_ms=%8",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
					originalCause,
					AICF_Stage1Diagnostics.BaseKey(target),
					confirmedWaypointId,
					stablePolls,
					stableMs);
			recoveredDetails += string.Format(
				" required_stable_ms=%1 candidate_ms=%2 verification_kind=%3 counts_as_reliability_repair=%4 counts_as_stuck=%5 attempt_id=%6",
				requiredStableMs,
				lifetimeMs,
				verificationKind,
				countsAsReliabilityRepair,
				alreadyCountsAsStuck,
				repairAttemptId);
			AICF_Stage2Diagnostics.Info(confirmationEvent, recoveredDetails);
			// A reachable intermediate leg may outlive the durability window. Keep
			// its route revision so a later legitimate leg completion rebuilds the
			// next connected leg instead of falling back to the original unreachable
			// objective endpoint. Objective completion and strategic retarget still
			// clear the chain explicitly.
			if (slot.GetFalseCompletionEndpointRevision() <= 0)
				slot.ResetFalseCompletionRecovery();
			slot.ClearPendingOrderRecovery();
			return;
		}

		bool completedPointRepair = countsAsReliabilityRepair &&
			slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION;
		float completedPointDistanceMeters;
		if (completedPointRepair && failureReason == "WAYPOINT_NOT_CURRENT" &&
			terminalOutcome == "GROUP_CALLBACK_COMPLETED" &&
			TryResolveCompletedPointRepairReplacement(
				slot, faction, repairAttemptId, completedPointDistanceMeters))
		{
			// RebuildCurrentOrder clears pending state while replacing the point
			// waypoint. Close this candidate before that mutation; the fresh hold
			// has not passed a durability window and receives no repair success.
			if (!RecordPendingOrderRepairTerminal(
				slot, faction, "SUPERSEDED", "POINT_HOLD_REFRESH",
				"COMPLETED_AT_POINT_REPLACEMENT"))
			{
				return;
			}
			slot.ClearPendingOrderRecovery();
			RefreshCompletedPointHold(slot, faction, completedPointDistanceMeters);
			return;
		}

		// Proximity is confirmation only after the stock group explicitly reports
		// completion for this exact waypoint. A removed or unobserved waypoint at the
		// objective remains a failed durability candidate.
		if (!completedPointRepair && terminalOutcome == "GROUP_CALLBACK_COMPLETED" &&
			TryHoldCompletedOrderAtObjective(slot, faction, failureReason))
		{
			string completionReason = "TARGET_COMPLETED";
			string confirmationBasis = "COMPLETED_AT_OBJECTIVE";
			if (terminalOutcome == "GROUP_CALLBACK_COMPLETED")
			{
				completionReason = "WAYPOINT_COMPLETED";
				confirmationBasis = "GROUP_CALLBACK_COMPLETED";
			}
			string completionEvent = "ORDER_BINDING_STABLE";
			if (countsAsReliabilityRepair)
			{
				RecordPendingOrderRepairTerminal(
					slot,
					faction,
					"CONFIRMED",
					completionReason,
					confirmationBasis);
				completionEvent = "ORDER_RECOVERED";
			}
			else if (!alreadyCountsAsStuck)
			{
				m_iOrderBindingVerifications++;
			}
			AICF_Stage2Diagnostics.Info(
				completionEvent,
				string.Format(
					"faction=%1 slot=%2 cause=%3 target=%4 verification_kind=%5 confirmation_basis=%6 candidate_ms=%7 attempt_id=%8",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					originalCause,
					AICF_Stage1Diagnostics.BaseKey(target),
					DescribePendingOrderVerificationKind(
						countsAsReliabilityRepair,
						alreadyCountsAsStuck),
					confirmationBasis,
					lifetimeMs,
					repairAttemptId) + string.Format(
					" terminal_outcome=%1 terminal_provenance=%2 terminal_age_ms=%3",
					terminalOutcomeDetails,
					terminalProvenance,
					terminalAgeMs));
			slot.ResetFalseCompletionRecovery();
			slot.ClearPendingOrderRecovery();
			return;
		}

		// Короткий участок (в том числе ожидание tile) может закончиться раньше
		// durability window. Проверяем именно его endpoint и callback, а не базу.
		if (m_OrderPlanner.HasCompletedApproachLeg(slot, faction))
		{
			if (countsAsReliabilityRepair)
				RecordPendingOrderRepairTerminal(slot, faction, "SUPERSEDED", "INFANTRY_APPROACH_LEG_ARRIVED", "PHYSICAL_ROUTE_ARRIVAL");
			if (alreadyCountsAsStuck)
				slot.SupersedePendingStuckRecoveryEvidence("INFANTRY_APPROACH_LEG_ARRIVED");
			slot.ClearPendingOrderRecovery();
			m_OrderPlanner.TryAdvanceStuckRoute(slot, faction);
			return;
		}

		string verificationFailureReason = failureReason;
		if (failureReason == "WAYPOINT_NOT_CURRENT")
		{
			if (terminalOutcome == "GROUP_CALLBACK_COMPLETED")
				verificationFailureReason = "WAYPOINT_COMPLETED_OUTSIDE_OBJECTIVE";
			else if (terminalOutcome == "GROUP_CALLBACK_REMOVED")
				verificationFailureReason = "WAYPOINT_REMOVED_CALLBACK";
			else if (terminalOutcome.IsEmpty())
				verificationFailureReason = "WAYPOINT_TERMINAL_UNOBSERVED";
		}

		string expectedWaypointId = string.Format("%1", expectedWaypoint.GetID());
		string currentWaypointId = "NONE";
		if (currentWaypoint)
			currentWaypointId = string.Format("%1", currentWaypoint.GetID());

		float distanceMeters = -1.0;
		IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
		vector targetPosition;
		if (leader && m_OrderPlanner.TryResolveSlotTargetPosition(slot, target, targetPosition))
		{
			distanceMeters = Math.Sqrt(vector.DistanceSqXZ(
				leader.GetOrigin(),
				targetPosition));
		}
		else if (leader && expectedWaypoint)
		{
			distanceMeters = Math.Sqrt(vector.DistanceSqXZ(
				leader.GetOrigin(),
				expectedWaypoint.GetOrigin()));
		}
		float physicalProgressMeters = slot.GetPendingOrderRecoveryPhysicalProgressMeters();
		if (verificationFailureReason == "WAYPOINT_COMPLETED_OUTSIDE_OBJECTIVE")
		{
			bool noPhysicalProgress = physicalProgressMeters < FALSE_COMPLETION_NO_PROGRESS_METERS;
			bool completedRecoveryLeg = slot.GetFalseCompletionEndpointRevision() > 0 &&
				!noPhysicalProgress;
			int endpointAttempt = slot.RecordFalseWaypointCompletion(
				expectedWaypoint.GetOrigin(),
				noPhysicalProgress);
			int noProgressAttempt = slot.GetFalseCompletionNoProgressCount();
			string falseCompletionDetails = string.Format(
				"faction=%1 slot=%2 stable_slot=%3 numeric_slot=%4 group_generation=%5 assignment_revision=%6 target=%7",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetStableSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				AICF_Stage1Diagnostics.BaseKey(target));
			falseCompletionDetails += string.Format(
				" waypoint=%1 endpoint=%2 objective_distance_m=%3 physical_progress_m=%4 lifetime_ms=%5 endpoint_revision=%6 no_progress_attempt=%7 endpoint_budget=%8",
				expectedWaypointId,
				expectedWaypoint.GetOrigin(),
				distanceMeters,
				physicalProgressMeters,
				lifetimeMs,
				endpointAttempt,
				noProgressAttempt,
				FALSE_COMPLETION_ENDPOINT_BUDGET);
			if (completedRecoveryLeg)
			{
				AICF_Stage2Diagnostics.Info(
					"RECOVERY_ROUTE_LEG_COMPLETED",
					falseCompletionDetails +
					" callback=GROUP_CALLBACK_COMPLETED physical_confirmation=ROUTE_LEG_PROGRESS next_action=NEXT_REACHABLE_LEG");
				if (countsAsReliabilityRepair)
				{
					RecordPendingOrderRepairTerminal(
						slot,
						faction,
						"SUPERSEDED",
						"RECOVERY_ROUTE_LEG_COMPLETED",
						"PHYSICAL_ROUTE_PROGRESS");
				}
				if (alreadyCountsAsStuck)
					slot.SupersedePendingStuckRecoveryEvidence("RECOVERY_ROUTE_LEG_COMPLETED");
				slot.ClearPendingOrderRecovery();
				TryRecoverOrder(
					factionState,
					slot,
					faction,
					"RECOVERY_ROUTE_LEG_COMPLETED");
				return;
			}
			falseCompletionDetails += string.Format(
				" callback=GROUP_CALLBACK_COMPLETED physical_confirmation=REJECTED no_physical_progress=%1 reliability_budget_consumed=0",
				noPhysicalProgress);
			AICF_Stage2Diagnostics.Warning("FALSE_COMPLETION", falseCompletionDetails);

			if (countsAsReliabilityRepair)
			{
				RecordPendingOrderRepairTerminal(
					slot,
					faction,
					"SUPERSEDED",
					"FALSE_COMPLETION_ENDPOINT_REJECTED",
					"PHYSICAL_OBJECTIVE_CHECK");
			}
			if (alreadyCountsAsStuck)
				slot.SupersedePendingStuckRecoveryEvidence("FALSE_COMPLETION_ENDPOINT_REJECTED");
			slot.ClearPendingOrderRecovery();

			if (noProgressAttempt >= FALSE_COMPLETION_ENDPOINT_BUDGET)
			{
				bool holdCommitted = leader && m_OrderPlanner.HoldPositionForTemporaryRouteReplan(
					slot,
					faction,
					target,
					leader.GetOrigin());
				AICF_Stage2Diagnostics.Warning(
					"FALSE_COMPLETION_ENDPOINTS_EXHAUSTED",
					falseCompletionDetails + string.Format(
						" action=TEMPORARY_ROUTE_REPLAN_HOLD hold_ms=%1 hold_committed=%2 next_action=FULL_STRATEGIC_REPLAN",
						FALSE_COMPLETION_REPLAN_HOLD_MS,
						holdCommitted));
				return;
			}
			TryRecoverOrder(
				factionState,
				slot,
				faction,
				"FALSE_COMPLETION_ENDPOINT_REJECTED");
			return;
		}

		int recoveryAttempt = slot.GetStuckRecoveryCount() + 1;
		if (alreadyCountsAsStuck)
			recoveryAttempt = slot.GetStuckRecoveryCount();
		int stablePollsBeforeFailure = slot.GetPendingOrderRecoveryStablePolls();
		int stableMsBeforeFailure = slot.GetPendingOrderRecoveryStableElapsedMs();
		string unstableDetails = string.Format(
			"faction=%1 slot=%2 role=%3 original_cause=%4 failure=%5 target=%6 distance_m=%7 expected_waypoint=%8",
			faction.GetFactionKey(),
			slot.GetSlotId(),
			AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
			originalCause,
			failureReason,
			AICF_Stage1Diagnostics.BaseKey(target),
			distanceMeters,
			expectedWaypointId);
		unstableDetails += string.Format(
			" current_waypoint=%1 tracked_in_queue=%2 queue_count=%3 lifetime_ms=%4 stable_polls=%5 stable_ms=%6",
			currentWaypointId,
			trackedInQueue,
			queueCount,
			lifetimeMs,
			stablePollsBeforeFailure,
			stableMsBeforeFailure);
		unstableDetails += string.Format(
			" attempt=%1 already_counted_as_stuck=%2 counts_as_reliability_repair=%3 verification_kind=%4 attempt_id=%5",
			recoveryAttempt,
			alreadyCountsAsStuck,
			countsAsReliabilityRepair,
			DescribePendingOrderVerificationKind(
				countsAsReliabilityRepair,
				alreadyCountsAsStuck),
			repairAttemptId);
		unstableDetails += string.Format(
			" classified_failure=%1 terminal_outcome=%2 terminal_provenance=%3 terminal_age_ms=%4",
			verificationFailureReason,
			terminalOutcomeDetails,
			terminalProvenance,
			terminalAgeMs);
		AICF_Stage2Diagnostics.Warning("ORDER_RECOVERY_UNSTABLE", unstableDetails);
		RecordPendingOrderVerificationFailure(
			slot,
			faction,
			verificationFailureReason);

		if (alreadyCountsAsStuck && slot.HasPendingStuckRecoveryEvidence())
		{
			int evidenceAttempt = slot.GetPendingStuckRecoveryAttempt();
			int evidenceAgeMs = slot.GetPendingStuckRecoveryEvidenceAgeMs();
			string evidenceWaypointId = WaypointKey(
				slot.GetPendingStuckRecoveryWaypoint());
			slot.CompletePendingStuckRecoveryEvidence("ORDER_BINDING_UNSTABLE");
			AICF_Stage2Diagnostics.Info(
				"GROUP_STUCK_RECOVERY",
				string.Format(
					"faction=%1 slot=%2 action=CONFIRM_EXECUTION success=0 attempt=%3 order_issue_succeeded=1 movement_resumed=0 route_progress_resumed=0 evidence_state=ORDER_BINDING_UNSTABLE evidence_age_ms=%4 evidence_waypoint=%5",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					evidenceAttempt,
					evidenceAgeMs,
					evidenceWaypointId));
		}

		slot.ClearPendingOrderRecovery();
		bool consumesStuckBudget = !alreadyCountsAsStuck && !countsAsReliabilityRepair;
		if (consumesStuckBudget)
		{
			// Vehicle-handoff binding still uses the bounded per-slot budget. A
			// reliability repair is a waypoint-lifecycle outcome, not evidence that
			// the group itself is physically stuck; MonitorGroupProgress owns that
			// independent classification and budget.
			slot.RecordStuckRecovery(distanceMeters);
		}

		bool enforceStuckBudget = alreadyCountsAsStuck || consumesStuckBudget;
		if (enforceStuckBudget &&
			slot.GetStuckRecoveryCount() >= m_Stage2Config.GetMaxStuckRecoveries())
		{
			HoldPersistentStuckGroup(factionState, faction, slot, target, distanceMeters);
			return;
		}

		TryRecoverOrder(factionState, slot, faction, verificationFailureReason);
	}

	protected void RecordPendingOrderVerificationFailure(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string reason)
	{
		if (!slot || !slot.HasPendingOrderRecovery())
			return;

		if (slot.PendingOrderRecoveryCountsAsReliabilityAttempt())
		{
			RecordPendingOrderRepairTerminal(
				slot,
				faction,
				"FAILED",
				reason,
				"VERIFICATION_REJECTED");
		}
		else if (!slot.PendingOrderRecoveryCountsAsStuckRecovery())
			m_iOrderBindingVerificationFailures++;
	}

	protected bool RecordPendingOrderRepairTerminal(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string outcome,
		string reason,
		string confirmationBasis)
	{
		if (!slot || !slot.HasPendingOrderRecovery() ||
			!slot.PendingOrderRecoveryCountsAsReliabilityAttempt())
		{
			return false;
		}

		if (outcome == "CONFIRMED")
			m_iOrderRecoveries++;
		else if (outcome == "FAILED")
		{
			m_iOrderRecoveryFailures++;
			slot.RecordOrderReliabilityRepairFailure();
		}
		else if (outcome == "SUPERSEDED")
			m_iOrderRecoverySuperseded++;
		else
			return false;

		string factionKey = "UNKNOWN";
		if (faction)
			factionKey = faction.GetFactionKey();
		AIWaypoint waypoint = slot.GetPendingOrderRecoveryWaypoint();
		string waypointId = "NONE";
		if (waypoint)
			waypointId = waypoint.GetID().ToString();
		string terminalDetails = string.Format(
			"attempt_id=%1 faction=%2 slot=%3 outcome=%4 reason=%5 confirmation_basis=%6 target=%7 waypoint=%8",
			slot.GetPendingOrderRecoveryReliabilityAttemptId(),
			factionKey,
			slot.GetSlotId(),
			outcome,
			reason,
			confirmationBasis,
			AICF_Stage1Diagnostics.BaseKey(
				slot.GetPendingOrderRecoveryTargetBase()),
			waypointId);
		terminalDetails += string.Format(
			" candidate_ms=%1 assignment_revision=%2 current_assignment_revision=%3 group_generation=%4 current_group_generation=%5",
			slot.GetPendingOrderRecoveryElapsedMs(),
			slot.GetPendingOrderRecoveryAssignmentRevision(),
			slot.GetStrategicAssignmentRevision(),
			slot.GetPendingOrderRecoveryGroupGeneration(),
			slot.GetSpawnGeneration());
		if (outcome == "FAILED")
			AICF_Stage2Diagnostics.Warning("ORDER_REPAIR_ATTEMPT_TERMINATED", terminalDetails);
		else
			AICF_Stage2Diagnostics.Info("ORDER_REPAIR_ATTEMPT_TERMINATED", terminalDetails);
		return true;
	}

	protected void RecordImmediateOrderRepairFailure(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		int attemptId,
		string reason)
	{
		m_iOrderRecoveryFailures++;
		if (slot)
			slot.RecordOrderReliabilityRepairFailure();
		string factionKey = "UNKNOWN";
		if (faction)
			factionKey = faction.GetFactionKey();
		string targetKey = "NONE";
		string waypointId = "NONE";
		int assignmentRevision;
		int groupGeneration;
		if (slot)
		{
			targetKey = AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase());
			if (slot.GetWaypoint())
				waypointId = slot.GetWaypoint().GetID().ToString();
			assignmentRevision = slot.GetStrategicAssignmentRevision();
			groupGeneration = slot.GetSpawnGeneration();
		}
		AICF_Stage2Diagnostics.Warning(
			"ORDER_REPAIR_ATTEMPT_TERMINATED",
			string.Format(
				"attempt_id=%1 faction=%2 slot=%3 outcome=FAILED reason=%4 confirmation_basis=ISSUE_REJECTED target=%5 waypoint=%6 candidate_ms=0 assignment_revision=%7 group_generation=%8",
				attemptId,
				factionKey,
				slot.GetSlotId(),
				reason,
				targetKey,
				waypointId,
				assignmentRevision,
				groupGeneration));
	}

	protected void RecordImmediateOrderRepairSuperseded(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		int attemptId,
		string reason)
	{
		if (!slot || !faction || attemptId <= 0)
			return;

		m_iOrderRecoverySuperseded++;
		string waypointId = "NONE";
		if (slot.GetWaypoint())
			waypointId = slot.GetWaypoint().GetID().ToString();
		AICF_Stage2Diagnostics.Info(
			"ORDER_REPAIR_ATTEMPT_TERMINATED",
			string.Format(
				"attempt_id=%1 faction=%2 slot=%3 outcome=SUPERSEDED reason=%4 confirmation_basis=TEMPORARY_ROUTE_REPLAN_HOLD target=%5 waypoint=%6 candidate_ms=0 assignment_revision=%7 group_generation=%8",
				attemptId,
				faction.GetFactionKey(),
				slot.GetSlotId(),
				reason,
				AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
				waypointId,
				slot.GetStrategicAssignmentRevision(),
				slot.GetSpawnGeneration()));
	}

	protected bool ApplyOrderReliabilityRepairBudgetFallback(
		AICF_FactionState factionState,
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string trigger)
	{
		if (!factionState || !slot || !faction ||
			!slot.IsOrderReliabilityRepairFailureBudgetExhausted(
				ORDER_RELIABILITY_REPAIR_FAILURE_BUDGET))
		{
			return false;
		}
		bool firstExhaustion =
			slot.MarkOrderReliabilityRepairBudgetExhaustionReported();
		if (!firstExhaustion)
			return true;

		SCR_CampaignMilitaryBaseComponent target = slot.GetTargetBase();
		SCR_AIGroup group = slot.GetGroup();
		string fallbackAction = "WAIT_STRATEGIC_REPLAN";
		bool fallbackCommitted;
		if (!m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction) &&
			!m_bGraphRebuildNeeded && !m_bReplanScheduled)
		{
			fallbackAction = "AUTHORITY_REPLAN";
			fallbackCommitted = AssignFactionStrategicOrder(slot, faction, "REPAIR_BUDGET_TARGET_INVALID");
		}
		else if (slot.IsPersistentStuckFieldHold())
		{
			fallbackAction = "FIELD_HOLD_ALREADY_ACTIVE";
			fallbackCommitted = true;
		}
		else if (group && slot.HasStrategicDestination() &&
			m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction))
		{
			IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
			if (leader)
			{
				fallbackAction = "FIELD_HOLD";
				if (m_GroupCohesionPolicy)
					m_GroupCohesionPolicy.NormalizeAfterMovementFailure(group);
				fallbackCommitted = m_OrderPlanner.HoldPositionForPersistentStuck(
					slot,
					faction,
					target,
					leader.GetOrigin());
			}
			else
			{
				fallbackAction = "WAIT_ALIVE_LEADER";
			}
		}

		string budgetDetails = string.Format(
			"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 assignment_revision=%5 failures=%6 budget=%7 trigger=%8",
			faction.GetFactionKey(),
			slot.GetSlotKey(),
			slot.GetSlotId(),
			slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(),
			slot.GetOrderReliabilityRepairFailureCount(),
			ORDER_RELIABILITY_REPAIR_FAILURE_BUDGET,
			trigger);
		budgetDetails += string.Format(
			" budget_domain=RELIABILITY_REPAIR stuck_recovery_count=%1 fallback_action=%2 fallback_committed=%3 repair_retry=BLOCKED_UNTIL_ASSIGNMENT_OR_GENERATION_CHANGE",
			slot.GetStuckRecoveryCount(),
			fallbackAction,
			fallbackCommitted);
		AICF_Stage2Diagnostics.Warning(
			"ORDER_REPAIR_FAILURE_BUDGET_EXHAUSTED",
			budgetDetails);
		AICF_Stage2Diagnostics.Info(
			"ORDER_REPAIR_FAILURE_FALLBACK",
			budgetDetails + " terminal=1 entity_preserved=1 roster_recreated=0");
		return true;
	}

	protected void SupersedePendingOrderRecovery(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string reason)
	{
		if (!slot || !slot.HasPendingOrderRecovery())
			return;

		bool reliabilityRepair = slot.PendingOrderRecoveryCountsAsReliabilityAttempt();
		bool stuckRecovery = slot.PendingOrderRecoveryCountsAsStuckRecovery();
		int attemptId = slot.GetPendingOrderRecoveryReliabilityAttemptId();
		string verificationKind = DescribePendingOrderVerificationKind(
			reliabilityRepair,
			stuckRecovery);
		if (reliabilityRepair)
		{
			RecordPendingOrderRepairTerminal(
				slot,
				faction,
				"SUPERSEDED",
				reason,
				"STRATEGIC_CONTEXT_CHANGE");
		}
		else if (!stuckRecovery)
		{
			m_iOrderBindingVerificationFailures++;
		}

		AICF_Stage2Diagnostics.Info(
			"ORDER_BINDING_VERIFICATION_SUPERSEDED",
			string.Format(
				"faction=%1 slot=%2 reason=%3 verification_kind=%4 attempt_id=%5 candidate_ms=%6",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				reason,
				verificationKind,
				attemptId,
				slot.GetPendingOrderRecoveryElapsedMs()));
		if (stuckRecovery)
			slot.SupersedePendingStuckRecoveryEvidence(reason);
		slot.ClearPendingOrderRecovery();
	}

	protected string DescribePendingOrderVerificationKind(
		bool countsAsReliabilityRepair,
		bool countsAsStuckRecovery)
	{
		if (countsAsReliabilityRepair)
			return "RELIABILITY_REPAIR";
		if (countsAsStuckRecovery)
			return "STUCK_RECOVERY";
		return "VEHICLE_HANDOFF";
	}

	protected bool TryRecoverOrder(
		AICF_FactionState factionState,
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string failureReason)
	{
		if (!slot || !faction || slot.HasPendingOrderRecovery() || slot.IsRecruitingInfantry() || slot.IsResupplyingEquipment() ||
			slot.IsTemporaryRouteReplanHold() || slot.IsPersistentStuckFieldHold() ||
			slot.GetRouteRecoveryEpisode().IsBlocked(slot))
			return false;
		// Route-recovery ownership is persistent slot state, not the transient caller
		// reason. An immediate retry may be rate-limited and return later through the
		// generic task audit, while the same assignment/generation route episode lives.
		bool falseCompletionRouteRecovery =
			slot.GetFalseCompletionEndpointRevision() > 0;
		if (!falseCompletionRouteRecovery &&
			slot.IsOrderReliabilityRepairFailureBudgetExhausted(
			ORDER_RELIABILITY_REPAIR_FAILURE_BUDGET))
		{
			ApplyOrderReliabilityRepairBudgetFallback(
				factionState,
				slot,
				faction,
				failureReason);
			return false;
		}
		if (!slot.CanAttemptOrderRecovery(m_Stage2Config.GetOrderRecoveryRetryMs()))
			return false;
		int requestedAtMs = System.GetTickCount();
		slot.MarkOrderRecoveryAttempt();
		m_iOrderRecoveryAttemptSequence++;
		int repairAttemptId = m_iOrderRecoveryAttemptSequence;

		string oldWaypointId = "NONE";
		if (slot.GetWaypoint())
			oldWaypointId = slot.GetWaypoint().GetID().ToString();
		string vehicleState = "NONE";
		AICF_VehicleSlotView vehicleView;
		if (m_VehicleCoordinator)
			vehicleView = m_VehicleCoordinator.GetSlotView(slot);
		if (vehicleView)
			vehicleState = vehicleView.GetPhase();
		AICF_Stage35Diagnostics.Info(
			"ORDER_RESTORE_REQUESTED",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 trigger=RELIABILITY_AUDIT reason=%5 target=%6 old_waypoint=%7 vehicle_state=%8 taskless_age_ms=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
				failureReason,
				AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
				oldWaypointId,
				vehicleState,
				slot.GetMeaningfulTaskLostAgeMs()) + string.Format(
				" attempt_id=%1",
				repairAttemptId));

		bool recovered = m_OrderPlanner.RecoverOrder(
			slot,
			faction,
			m_ObjectiveGraph,
			m_TargetSelector,
			failureReason);
		// Count only planner calls which returned to the authoritative audit. A VM
		// exception during objective replacement must not create an attempt that can
		// never receive a terminal or pending classification.
		m_iOrderRecoveryAttempts++;
		bool verificationPending = slot.HasPendingOrderRecovery();
		bool countsAsReliabilityRepair = false;
		if (verificationPending)
		{
			countsAsReliabilityRepair =
				slot.MarkPendingOrderRecoveryAsReliabilityAttempt(repairAttemptId);
		}
		bool temporaryRouteReplanHoldCommitted = false;
		if (!recovered && falseCompletionRouteRecovery)
		{
			IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
			if (leader)
			{
				temporaryRouteReplanHoldCommitted =
					m_OrderPlanner.HoldPositionForTemporaryRouteReplan(
						slot,
						faction,
						slot.GetTargetBase(),
						leader.GetOrigin());
			}
			if (temporaryRouteReplanHoldCommitted)
			{
				RecordImmediateOrderRepairSuperseded(
					slot,
					faction,
					repairAttemptId,
					"FALSE_COMPLETION_ROUTE_REISSUE_REJECTED");
			}
		}
		string immediateFailure = string.Empty;
		if (!recovered && !temporaryRouteReplanHoldCommitted)
			immediateFailure = "PLANNER_REJECTED";
		else if (!temporaryRouteReplanHoldCommitted &&
			(!verificationPending || !countsAsReliabilityRepair))
		{
			immediateFailure = "DURABILITY_VERIFICATION_NOT_ARMED";
		}
		// Establish either a live pending classification or its immediate terminal
		// before optional waypoint diagnostics can dereference mutable engine state.
		if (!immediateFailure.IsEmpty())
		{
			RecordImmediateOrderRepairFailure(
				slot,
				faction,
				repairAttemptId,
				immediateFailure);
		}
		AIWaypoint newWaypoint = slot.GetWaypoint();
		string newWaypointId = "NONE";
		if (newWaypoint)
			newWaypointId = newWaypoint.GetID().ToString();
		array<AIWaypoint> waypointQueue = {};
		int queueCount;
		bool inQueue;
		bool isCurrent;
		if (slot.GetGroup())
		{
			queueCount = slot.GetGroup().GetWaypoints(waypointQueue);
			inQueue = newWaypoint && waypointQueue.Contains(newWaypoint);
			isCurrent = newWaypoint && slot.GetGroup().GetCurrentWaypoint() == newWaypoint;
		}
		bool postconditionMeaningful =
			(recovered || temporaryRouteReplanHoldCommitted) &&
			newWaypoint && inQueue && isCurrent;
		bool repairCandidateAccepted = postconditionMeaningful &&
			(temporaryRouteReplanHoldCommitted ||
			(verificationPending && countsAsReliabilityRepair));
		string failure = "NONE";
		if (!recovered && !temporaryRouteReplanHoldCommitted)
			failure = "PLANNER_REJECTED";
		else if (!temporaryRouteReplanHoldCommitted &&
			(!verificationPending || !countsAsReliabilityRepair))
		{
			failure = "DURABILITY_VERIFICATION_NOT_ARMED";
		}
		else if (!postconditionMeaningful)
			failure = "WAYPOINT_BIND_MISMATCH";
		string fallbackAction = "NONE";
		if (temporaryRouteReplanHoldCommitted)
			fallbackAction = "TEMPORARY_ROUTE_REPLAN_HOLD";
		int reliabilityBudgetConsumed = 0;
		if (!immediateFailure.IsEmpty())
			reliabilityBudgetConsumed = 1;
		if (!temporaryRouteReplanHoldCommitted &&
			(!recovered || !verificationPending || !countsAsReliabilityRepair))
		{
			if (slot.IsOrderReliabilityRepairFailureBudgetExhausted(
				ORDER_RELIABILITY_REPAIR_FAILURE_BUDGET))
			{
				ApplyOrderReliabilityRepairBudgetFallback(
					factionState,
					slot,
					faction,
					failure);
			}
		}
		AICF_Stage35Diagnostics.Info(
			"ORDER_RESTORE_RESULT",
			string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 group_generation=%4 success=%5 old_waypoint=%6 new_waypoint=%7 bound_to_group=%8 is_current=%9",
					faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				slot.GetSpawnGeneration(),
					repairCandidateAccepted,
				oldWaypointId,
				newWaypointId,
				inQueue,
				isCurrent) + string.Format(
				" queue_count=%1 postcondition_meaningful_task=%2 failure_reason=%3 latency_ms=%4 trigger=RELIABILITY_AUDIT reason=%5",
					queueCount,
				postconditionMeaningful,
				failure,
				System.GetTickCount(requestedAtMs),
					failureReason) + string.Format(
				" verification_pending=%1 counts_as_reliability_repair=%2",
					verificationPending,
					countsAsReliabilityRepair) + string.Format(
				" attempt_id=%1 fallback_action=%2 reliability_budget_consumed=%3",
				repairAttemptId,
				fallbackAction,
				reliabilityBudgetConsumed) + string.Format(
				" order_issued=%1 safe_hold=%2 movement_confirmation=PENDING",
				repairCandidateAccepted && !slot.IsTemporaryRouteReplanHold() && !slot.IsPersistentStuckFieldHold(),
				slot.IsTemporaryRouteReplanHold() || slot.IsPersistentStuckFieldHold()));
		if (recovered && !postconditionMeaningful)
			AICF_Stage35Diagnostics.Warning("WAYPOINT_BIND_MISMATCH", string.Format("faction=%1 slot=%2 waypoint=%3 queue_count=%4", faction.GetFactionKey(), slot.GetSlotKey(), newWaypointId, queueCount));
		return repairCandidateAccepted;
	}

	protected void MonitorGroupProgress(
		AICF_FactionState factionState,
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction)
	{
		if (!m_Stage2Config.GetStuckWatchdogEnabled())
			return;
		if (slot && (slot.IsPersistentStuckFieldHold() ||
			slot.IsAwaitingPlayerCommand()))
			return;

		SCR_AIGroup group = slot.GetGroup();
		AIWaypoint waypoint = slot.GetWaypoint();
		SCR_CampaignMilitaryBaseComponent target = slot.GetTargetBase();
		if (!group || !waypoint || !slot.HasStrategicDestination())
			return;

		IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
		if (!leader)
			return;

		vector leaderPosition = leader.GetOrigin();
		float distanceMeters = Math.Sqrt(vector.DistanceSqXZ(
			leaderPosition,
			waypoint.GetOrigin()));
		float evidenceThresholdMeters = Math.Max(
			1.0,
			m_Stage2Config.GetStuckProgressMeters());
		if (slot.HasPendingStuckRecoveryEvidence())
		{
			int evidenceAttempt = slot.GetPendingStuckRecoveryAttempt();
			int evidenceAgeMs = slot.GetPendingStuckRecoveryEvidenceAgeMs();
			string evidenceWaypointId = WaypointKey(
				slot.GetPendingStuckRecoveryWaypoint());
			if (!slot.IsPendingStuckRecoveryEvidenceContextCurrent())
			{
				slot.SupersedePendingStuckRecoveryEvidence("CONTEXT_INVALIDATED");
			}
			else
			{
				bool movementResumed;
				bool routeProgressResumed;
				float displacementMeters;
				float routeReductionMeters;
				bool executionConfirmed = slot.EvaluatePendingStuckRecoveryEvidence(
					leaderPosition,
					distanceMeters,
					evidenceThresholdMeters,
					movementResumed,
					routeProgressResumed,
					displacementMeters,
					routeReductionMeters);
				if (executionConfirmed)
				{
					int confirmedEpisodeId = slot.GetStuckEpisodeId();
					float confirmedAnchorDelta = slot.GetStuckEpisodeAnchorDelta(leaderPosition);
					slot.ConfirmPendingStuckRecoveryEvidence(distanceMeters);
					m_iStuckRecoveries++;
					string confirmedRecoveryDetails = string.Format(
						"faction=%1 slot=%2 action=CONFIRM_EXECUTION success=1 attempt=%3 order_issue_succeeded=1 movement_resumed=%4 route_progress_resumed=%5 displacement_m=%6 route_reduction_m=%7 evidence_age_ms=%8 threshold_m=%9",
						faction.GetFactionKey(),
						slot.GetSlotId(),
						evidenceAttempt,
						movementResumed,
						routeProgressResumed,
						displacementMeters,
						routeReductionMeters,
						evidenceAgeMs,
						evidenceThresholdMeters);
					confirmedRecoveryDetails += string.Format(
						" evidence_waypoint=%1 outcome=ROUTE_PROGRESS episode_id=%2 group_generation=%3 assignment_revision=%4 anchor_delta_m=%5",
						evidenceWaypointId,
						confirmedEpisodeId,
						slot.GetSpawnGeneration(),
						slot.GetStrategicAssignmentRevision(),
						confirmedAnchorDelta);
					AICF_Stage2Diagnostics.Info(
						"GROUP_STUCK_RECOVERY",
						confirmedRecoveryDetails);
				}
			}
		}
		float arrivalRadiusMeters = STUCK_WATCHDOG_IGNORE_RADIUS_METERS;
		if (slot.IsStuckRouteWaypoint())
			arrivalRadiusMeters = waypoint.GetCompletionRadius();
		if (slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
			arrivalRadiusMeters = POINT_DESTINATION_RADIUS_METERS;
		// Ожидание ALL у промежуточной точки ограничивает planner. Близость одного
		// лидера не завершает stuck episode и не сбрасывает watchdog каждый tick.
		if (distanceMeters <= arrivalRadiusMeters && !slot.IsStuckRouteWaypoint())
		{
			if (slot.HasPendingStuckRecoveryEvidence())
				m_iStuckRecoveries++;
			slot.ConfirmAtCurrentDestination(distanceMeters);
			return;
		}

		slot.ObserveCurrentDestinationProgress(
			distanceMeters,
			m_Stage2Config.GetStuckProgressMeters());
		if (!slot.IsStuck(m_Stage2Config.GetStuckTimeoutMs()))
			return;

		if (slot.HasPendingStuckRecoveryEvidence())
		{
			bool movementResumed;
			bool routeProgressResumed;
			float displacementMeters;
			float routeReductionMeters;
			slot.EvaluatePendingStuckRecoveryEvidence(
				leaderPosition,
				distanceMeters,
				evidenceThresholdMeters,
				movementResumed,
				routeProgressResumed,
				displacementMeters,
				routeReductionMeters);
			int failedAttempt = slot.GetPendingStuckRecoveryAttempt();
			int failedEvidenceAgeMs = slot.GetPendingStuckRecoveryEvidenceAgeMs();
			string failedEvidenceWaypointId = WaypointKey(
				slot.GetPendingStuckRecoveryWaypoint());
			string failedOutcome = "TIMEOUT";
			if (movementResumed && routeReductionMeters <= 0)
				failedOutcome = "MOVEMENT_ONLY_REGRESSED";
			else if (movementResumed)
				failedOutcome = "MOVEMENT_ONLY";
			int failedEpisodeId = slot.GetStuckEpisodeId();
			float failedAnchorDelta = slot.GetStuckEpisodeAnchorDelta(leaderPosition);
			slot.CompletePendingStuckRecoveryEvidence(failedOutcome);
			AICF_Stage2Diagnostics.Info(
				"GROUP_STUCK_RECOVERY",
				string.Format(
					"faction=%1 slot=%2 action=CONFIRM_EXECUTION success=0 attempt=%3 order_issue_succeeded=1 movement_resumed=%4 route_progress_resumed=%5 displacement_m=%6 route_reduction_m=%7 evidence_state=TIMEOUT evidence_age_ms=%8",
					faction.GetFactionKey(),
					slot.GetSlotId(),
					failedAttempt,
					movementResumed,
					routeProgressResumed,
					displacementMeters,
					routeReductionMeters,
					failedEvidenceAgeMs) + string.Format(
					" threshold_m=%1 evidence_waypoint=%2 outcome=%3 episode_id=%4 group_generation=%5 assignment_revision=%6 anchor_delta_m=%7",
					evidenceThresholdMeters,
					failedEvidenceWaypointId,
					failedOutcome,
					failedEpisodeId,
					slot.GetSpawnGeneration(),
					slot.GetStrategicAssignmentRevision(),
					failedAnchorDelta));
		}

		int recoveryAttempt = slot.GetStuckRecoveryCount() + 1;
		int stuckEpisodeId = slot.EnsureStuckEpisode(leaderPosition, distanceMeters);
		float stuckAnchorDelta = slot.GetStuckEpisodeAnchorDelta(leaderPosition);
		m_iStuckDetections++;
		AICF_Stage2Diagnostics.Warning(
			"GROUP_STUCK_DETECTED",
			string.Format(
				"faction=%1 slot=%2 role=%3 target=%4 distance_m=%5 timeout_ms=%6 attempt=%7 episode_id=%8",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
				DescribeSlotTarget(slot),
				distanceMeters,
				m_Stage2Config.GetStuckTimeoutMs(),
				recoveryAttempt,
				stuckEpisodeId) + string.Format(
				" group=%1 group_generation=%2 assignment_revision=%3 waypoint=%4 order_role=%5 anchor=%6 anchor_delta_m=%7",
				GroupKey(group),
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				WaypointKey(waypoint),
				AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
				slot.GetStuckEpisodeAnchor(),
				stuckAnchorDelta));

		// Allow the configured number of real route rebuilds. If all of them fail to
		// produce leader progress, preserve the field group under a durable local
		// hold instead of deleting it and teleporting its replacement to a MOB.
		if (slot.GetStuckRecoveryCount() >= m_Stage2Config.GetMaxStuckRecoveries())
		{
			HoldPersistentStuckGroup(factionState, faction, slot, target, distanceMeters);
			return;
		}

		if (AICF_IsolatedNavmeshRecovery.TryRecover(slot, m_HiddenRecoveryWatchdog, m_Stage3Config))
		{
			m_GroupCohesionPolicy.NormalizeAfterMovementFailure(group);
			leaderPosition = leader.GetOrigin();
		}
		bool orderIssueSucceeded = m_OrderPlanner.RebuildCurrentOrder(
			slot,
			faction,
			"STUCK_ROUTE_REBUILD",
			true);
		if (!orderIssueSucceeded && !m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction))
		{
			orderIssueSucceeded = m_OrderPlanner.RecoverOrder(
				slot,
				faction,
				m_ObjectiveGraph,
				m_TargetSelector,
				"STUCK_TARGET_INVALID",
				true);
		}

		AIWaypoint recoveryWaypoint = slot.GetWaypoint();
		float recoveryRouteDistanceMeters = -1.0;
		if (orderIssueSucceeded && recoveryWaypoint)
		{
			recoveryRouteDistanceMeters = Math.Sqrt(vector.DistanceSqXZ(
				leaderPosition,
				recoveryWaypoint.GetOrigin()));
			slot.ArmPendingStuckRecoveryEvidence(
				group,
				target,
				recoveryWaypoint,
				leaderPosition,
				recoveryRouteDistanceMeters,
				recoveryAttempt);
		}
		float recoveryBaselineDistance = distanceMeters;
		if (recoveryRouteDistanceMeters >= 0)
			recoveryBaselineDistance = recoveryRouteDistanceMeters;
		slot.RecordStuckRecovery(recoveryBaselineDistance);
		slot.RecordStuckRecoveryAttempt(slot.HasPendingStuckRecoveryEvidence());

		string recoveryEvidenceState = "NOT_ARMED";
		if (slot.HasPendingStuckRecoveryEvidence())
			recoveryEvidenceState = "PENDING";
		string recoveryOutcome = "ISSUE_FAILED";
		if (slot.HasPendingStuckRecoveryEvidence())
			recoveryOutcome = "PENDING";
		AICF_Stage2Diagnostics.Info(
			"GROUP_STUCK_RECOVERY",
			string.Format(
				"faction=%1 slot=%2 action=REBUILD_ORDER success=0 attempt=%3 order_issue_succeeded=%4 movement_resumed=0 route_progress_resumed=0 evidence_state=%5 threshold_m=%6 recovery_waypoint=%7",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				recoveryAttempt,
				orderIssueSucceeded,
				recoveryEvidenceState,
				evidenceThresholdMeters,
				WaypointKey(recoveryWaypoint)) + string.Format(
				" outcome=%1 episode_id=%2 group_generation=%3 assignment_revision=%4 anchor=%5 anchor_delta_m=%6 terminal=%7",
				recoveryOutcome,
				stuckEpisodeId,
				slot.GetSpawnGeneration(),
				slot.GetStrategicAssignmentRevision(),
				slot.GetStuckEpisodeAnchor(),
				stuckAnchorDelta,
				!slot.HasPendingStuckRecoveryEvidence()));

	}

	protected void HoldPersistentStuckGroup(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		AICF_GroupSlot slot,
		SCR_CampaignMilitaryBaseComponent target,
		float distanceMeters)
	{
		if (!factionState || !faction || !slot || !slot.MarkPersistentStuckReported())
			return;

		SCR_AIGroup group = slot.GetGroup();
		if (!group)
			return;

		string groupKey = GroupKey(group);
		IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
		if (!leader)
			return;
		vector fieldPosition = leader.GetOrigin();
		AICF_Stage2Diagnostics.Warning(
			"GROUP_STUCK_PERSISTENT",
			string.Format(
				"faction=%1 slot=%2 group=%3 target=%4 distance_m=%5 recoveries=%6 action=FIELD_HOLD entity_preserved=1 ticket_policy=NONE episode_id=%7 group_generation=%8",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				groupKey,
				DescribeSlotTarget(slot),
				distanceMeters,
				slot.GetStuckRecoveryCount(),
				slot.GetStuckEpisodeId(),
				slot.GetSpawnGeneration()) + string.Format(
				" assignment_revision=%1 anchor=%2 anchor_delta_m=%3",
				slot.GetStrategicAssignmentRevision(),
				slot.GetStuckEpisodeAnchor(),
				slot.GetStuckEpisodeAnchorDelta(fieldPosition)));

		m_GroupCohesionPolicy.NormalizeAfterMovementFailure(group);
		if (!m_OrderPlanner.HoldPositionForPersistentStuck(
			slot,
			faction,
			target,
			fieldPosition))
		{
			AICF_Stage2Diagnostics.Error(
				"STUCK_FIELD_HOLD_REJECTED",
				string.Format("faction=%1 slot=%2 group=%3 target=%4", faction.GetFactionKey(), slot.GetSlotId(), groupKey, DescribeSlotTarget(slot)));
			return;
		}

		m_iStuckFieldHolds++;
		AICF_Stage2Diagnostics.Info(
			"GROUP_STUCK_FIELD_HOLD",
			string.Format(
				"faction=%1 slot=%2 group=%3 target=%4 position=[%5,%6,%7] entity_preserved=1 group_generation=%8",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				groupKey,
				DescribeSlotTarget(slot),
				fieldPosition[0],
				fieldPosition[1],
				fieldPosition[2],
				slot.GetSpawnGeneration()) + string.Format(
				" assignment_revision=%1 episode_id=%2 anchor=%3 anchor_delta_m=0 resume=CONTEXT_OR_BOUNDED_REVIEW auto_retry=BOUNDED offscreen_recovery=NOT_IMPLEMENTED ticket_policy=NONE",
				slot.GetStrategicAssignmentRevision(),
				slot.GetPersistentStuckEpisodeId(),
				slot.GetPersistentStuckAnchor()));
	}

	protected void ResumePersistentStuckFieldHold(
		AICF_GroupSlot slot,
		SCR_CampaignFaction faction,
		string reason)
	{
		if (!slot || !slot.IsPersistentStuckFieldHold())
			return;

		string factionKey = "NONE";
		if (faction)
			factionKey = faction.GetFactionKey();
		string groupKey = GroupKey(slot.GetGroup());
		int episodeId = slot.GetPersistentStuckEpisodeId();
		int groupGeneration = slot.GetSpawnGeneration();
		int assignmentRevision = slot.GetStrategicAssignmentRevision();
		vector anchor = slot.GetPersistentStuckAnchor();
		slot.ResumeFromPersistentStuckFieldHold(reason);
		AICF_Stage2Diagnostics.Info(
			"GROUP_STUCK_FIELD_RESUMED",
			string.Format(
				"faction=%1 slot=%2 group=%3 group_generation=%4 assignment_revision=%5 episode_id=%6 anchor=%7",
				factionKey,
				slot.GetSlotId(),
				groupKey,
				groupGeneration,
				assignmentRevision,
				episodeId,
				anchor) + string.Format(
				" trigger=CONTEXT_OR_BOUNDED_REVIEW reason=%1 auto_retry=BOUNDED entity_preserved=1 ticket_policy=NONE",
				reason));
	}

	protected void AuditLifecycleInvariants()
	{
		m_iLifecycleAudits++;
		array<SCR_AIGroup> seenGroups = {};
		AuditFactionLifecycle(m_USState, m_USFaction, seenGroups);
		AuditFactionLifecycle(m_USSRState, m_USSRFaction, seenGroups);

		int concurrentSpawns = CountConcurrentReplacementSpawns();
		if (concurrentSpawns > m_Stage2Config.GetMaxConcurrentReplacementSpawns())
		{
			AICF_Stage2Diagnostics.Error(
				"SPAWN_CONCURRENCY_INVARIANT_FAILED",
				string.Format(
					"active=%1 limit=%2",
					concurrentSpawns,
					m_Stage2Config.GetMaxConcurrentReplacementSpawns()));
		}
	}

	protected void AuditFactionLifecycle(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction,
		array<SCR_AIGroup> seenGroups)
	{
		if (!factionState || !faction)
			return;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;

			SCR_AIGroup group = slot.GetGroup();
			if (!group)
				continue;

			if (seenGroups.Contains(group))
			{
				AICF_Stage2Diagnostics.Error(
					"DUPLICATE_GROUP_BINDING",
					string.Format(
						"faction=%1 slot=%2 group=%3",
						faction.GetFactionKey(),
						slotId,
						GroupKey(group)));
				continue;
			}
			seenGroups.Insert(group);

			AICF_EGroupSlotState state = slot.GetState();
			if (state != AICF_EGroupSlotState.SPAWNING && state != AICF_EGroupSlotState.READY)
			{
				AICF_Stage2Diagnostics.Error(
					"GROUP_SLOT_STATE_INVARIANT_FAILED",
					string.Format(
						"faction=%1 slot=%2 state=%3 group=%4",
						faction.GetFactionKey(),
						slotId,
						AICF_Stage1Diagnostics.StateToString(state),
						GroupKey(group)));
			}
		}
	}

	protected bool TryCaptureArrivedRelay(AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		if (!Replication.IsServer() || !slot || !faction || slot.GetRole() != AICF_EGroupRole.ATTACK)
			return false;

		SCR_CampaignMilitaryBaseComponent relay = slot.GetTargetBase();
		if (!relay || !relay.GetOwner() || !relay.IsInitialized() ||
			relay.GetType() != SCR_ECampaignBaseType.RELAY ||
			relay.GetFaction() == faction || !relay.IsValidTarget(faction))
		{
			return false;
		}

		// Only a slot that was explicitly assigned the stock relay smart-action
		// waypoint may use the server-side completion fallback.
		if (!SCR_SmartActionWaypoint.Cast(slot.GetWaypoint()))
			return false;

		SCR_AIGroup group = slot.GetGroup();
		if (!group)
			return false;

		int arrivedAgents = CountAliveAgentsNearRelay(group, relay);
		if (arrivedAgents <= 0)
			return false;

		FactionKey oldOwner = "NONE";
		if (relay.GetFaction())
			oldOwner = relay.GetFaction().GetFactionKey();

		relay.CaptureRelay(faction, SCR_CampaignMilitaryBaseComponent.INVALID_PLAYER_INDEX);
		if (relay.GetFaction() != faction)
			return false;

		AICF_Stage1Diagnostics.Info(
			"RELAY_CAPTURED_BY_AI",
			string.Format(
				"faction=%1 slot=%2 base=%3 old_owner=%4 agents_in_radius=%5 radius_m=%6",
				faction.GetFactionKey(),
				slot.GetSlotId(),
				AICF_Stage1Diagnostics.BaseKey(relay),
				oldOwner,
				arrivedAgents,
				RELAY_CAPTURE_RADIUS_METERS));
		return true;
	}

	protected int CountAliveAgentsNearRelay(
		SCR_AIGroup group,
		SCR_CampaignMilitaryBaseComponent relay)
	{
		if (!group || !relay || !relay.GetOwner())
			return 0;

		array<AIAgent> agents = {};
		group.GetAgents(agents);
		vector relayPosition = relay.GetOwner().GetOrigin();
		float radiusSquared = RELAY_CAPTURE_RADIUS_METERS * RELAY_CAPTURE_RADIUS_METERS;
		int count;
		foreach (AIAgent agent : agents)
		{
			if (!agent)
				continue;

			IEntity controlledEntity = agent.GetControlledEntity();
			ChimeraCharacter character = ChimeraCharacter.Cast(controlledEntity);
			if (!character)
				continue;

			CharacterControllerComponent controller = character.GetCharacterController();
			if (!controller || controller.GetLifeState() != ECharacterLifeState.ALIVE)
				continue;

			if (vector.DistanceSqXZ(controlledEntity.GetOrigin(), relayPosition) <= radiusSquared)
				count++;
		}

		return count;
	}

	protected void OnBaseFactionChanged(SCR_MilitaryBaseComponent rawBase, Faction newFaction)
	{
		if (m_bStopped || !Replication.IsServer())
			return;

		SCR_CampaignMilitaryBaseComponent base = SCR_CampaignMilitaryBaseComponent.Cast(rawBase);
		if (!base || !base.GetOwner() || !base.IsInitialized())
			return;

		FactionKey oldOwner = GetCachedBaseOwner(base);
		FactionKey newOwner = "NONE";
		if (newFaction)
			newOwner = newFaction.GetFactionKey();

		SetCachedBaseOwner(base, newOwner);
		if (oldOwner == newOwner)
			return;

		m_bObservedCapture = true;
		m_iLastCaptureAtMs = AICF_Stage1Diagnostics.GetElapsedMs();
		m_bGraphRebuildNeeded = true;
		if (m_EconomySystem)
			m_EconomySystem.SetGraphContextReady(false);
		m_LastChangedBase = base;
		RecordPendingOwnerChange(base, oldOwner, newOwner);
		AICF_Stage1Diagnostics.Info(
			"BASE_OWNER_CHANGED",
			string.Format(
				"base=%1 old_owner=%2 new_owner=%3",
				AICF_Stage1Diagnostics.BaseKey(base),
				oldOwner,
				newOwner));

		if (!m_bReplanScheduled)
		{
			m_bReplanScheduled = true;
			GetGame().GetCallqueue().CallLater(ReplanAfterBaseChange, BASE_REPLAN_DELAY_MS, false);
		}
	}

	protected void ReplanAfterBaseChange()
	{
		m_bReplanScheduled = false;
		if (m_bStopped || !m_Campaign || !m_Campaign.IsRunning())
			return;

		array<SCR_CampaignMilitaryBaseComponent> objectiveBases = {};
		array<SCR_CampaignMilitaryBaseComponent> graphBases = {};
		if (!m_ConflictAdapter.CollectBases(m_Campaign, objectiveBases, graphBases) ||
			!m_ObjectiveGraph.Build(graphBases, objectiveBases))
		{
			AICF_Stage1Diagnostics.Warning("GRAPH_REBUILD_FAILED", "Will retry after the next commander interval");
			return;
		}
		m_iStrategicBaseRevision++;
		if (m_EconomySystem)
			m_EconomySystem.SetGraphContextReady(true);
		if (m_VehicleCoordinator)
			m_VehicleCoordinator.NotifyStrategicContextChanged(
				m_iStrategicBaseRevision,
				"BASE_GRAPH_REBUILT");

		ReplanFactionAfterBaseChange(m_USState, m_USFaction);
		ReplanFactionAfterBaseChange(m_USSRState, m_USSRFaction);
		m_bGraphRebuildNeeded = false;
		m_LastChangedBase = null;
		m_aPendingOwnerChangedBases.Clear();
		m_aPendingOwnerChangeOldOwners.Clear();
		m_aPendingOwnerChangeNewOwners.Clear();
	}

	protected void ReplanFactionAfterBaseChange(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction)
	{
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;

			// A rebuilt graph is a new target-availability generation. Allow one fresh
			// diagnostic if the new snapshot still has no legal destination.
			slot.ResetTargetUnavailableReport();
			if (!slot.IsCombatReady())
				continue;
			// Base ownership may change while a survivor is retreating. Defer intent
			// revalidation until the reliability-owned retreat completion boundary.
			if (slot.IsLoneSurvivorRetreat())
				continue;
			if (slot.HasPendingOrderRecovery())
			{
				// Preserve a still-valid durability candidate. If the ownership change
				// invalidated it, terminalize its accounting before ReplaceOrder clears
				// the slot references.
				if (m_OrderPlanner.IsOrderValid(slot, faction))
					continue;
				SupersedePendingOrderRecovery(
					slot,
					faction,
					"BASE_GRAPH_REBUILT_ORDER_INVALID");
			}

			SCR_CampaignMilitaryBaseComponent oldTarget = slot.GetTargetBase();
			bool reassigned = false;
			bool vehicleControlled = m_VehicleCoordinator &&
				m_VehicleCoordinator.IsControllingMovement(slot);
			bool vehicleRestorePending = m_VehicleCoordinator &&
				m_VehicleCoordinator.IsRestorePending(slot);
			bool vehicleOwnsMovementOrRestore = vehicleControlled || vehicleRestorePending;
			bool waypointSuspendedByVehicle = m_VehicleCoordinator &&
				m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
			array<SCR_CampaignMilitaryBaseComponent> relevantLostBases = {};
			if (slot.GetRole() == AICF_EGroupRole.DEFEND)
			{
				for (int changeIndex = 0; changeIndex < m_aPendingOwnerChangedBases.Count(); changeIndex++)
				{
					SCR_CampaignMilitaryBaseComponent lostBase = m_aPendingOwnerChangedBases[changeIndex];
					if (m_aPendingOwnerChangeOldOwners[changeIndex] == faction.GetFactionKey() &&
						m_aPendingOwnerChangeNewOwners[changeIndex] != faction.GetFactionKey() &&
						IsDefendLossResponseRelevant(slot, lostBase))
					{
						relevantLostBases.Insert(lostBase);
					}
				}
			}

			if (!relevantLostBases.IsEmpty())
			{
				foreach (SCR_CampaignMilitaryBaseComponent lostBase : relevantLostBases)
				{
					bool responseChanged = AssignFactionLossResponseOrder(
						slot,
						faction,
						lostBase,
						waypointSuspendedByVehicle);
					reassigned = responseChanged || reassigned;
				}
				if (reassigned && vehicleControlled)
				{
					m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
						slot,
						faction,
						"BASE_OWNER_CHANGED_QRF",
						m_iStrategicBaseRevision);
				}
			}
			else if (vehicleOwnsMovementOrRestore)
			{
				reassigned = ReconcileFactionStrategicOrder(
					slot,
					faction,
					"BASE_OWNER_CHANGED",
					waypointSuspendedByVehicle);
				if (reassigned && vehicleControlled)
				{
					m_VehicleCoordinator.AdoptCurrentStrategicAssignment(
						slot,
						faction,
						"BASE_OWNER_CHANGED",
						m_iStrategicBaseRevision);
				}
			}
			else if (slot.IsPersistentStuckFieldHold())
			{
				SCR_CampaignMilitaryBaseComponent heldTarget = slot.GetTargetBase();
				if (m_OrderPlanner.IsCurrentStrategicDestinationValid(slot, faction))
				{
					vector heldPosition = slot.GetPersistentStuckAnchor();
					IEntity heldLeader = AICF_GroupRuntime.ResolveAliveLeader(slot.GetGroup());
					float heldAnchorDelta = 0;
					if (heldLeader)
					{
						heldPosition = heldLeader.GetOrigin();
						heldAnchorDelta = slot.GetPersistentStuckAnchorDelta(heldPosition);
					}
					AICF_Stage2Diagnostics.Info(
						"GROUP_STUCK_FIELD_HOLD_RETAINED",
						string.Format(
							"faction=%1 slot=%2 group=%3 group_generation=%4 assignment_revision=%5 target=%6 episode_id=%7",
							faction.GetFactionKey(),
							slot.GetSlotId(),
							GroupKey(slot.GetGroup()),
							slot.GetSpawnGeneration(),
							slot.GetStrategicAssignmentRevision(),
							AICF_Stage1Diagnostics.BaseKey(heldTarget),
							slot.GetPersistentStuckEpisodeId()) + string.Format(
							" anchor=%1 anchor_delta_m=%2 changed_base=%3 reason=ROUTE_CONTEXT_UNCHANGED next_action=WAIT_CONTEXT_OR_BOUNDED_REVIEW offscreen_recovery=NOT_IMPLEMENTED entity_preserved=1 ticket_policy=NONE",
							slot.GetPersistentStuckAnchor(),
							heldAnchorDelta,
							AICF_Stage1Diagnostics.BaseKey(m_LastChangedBase)));
				}
				else
				{
					ResumePersistentStuckFieldHold(
						slot,
						faction,
						"STRATEGIC_TARGET_INVALIDATED");
					reassigned = AssignFactionStrategicOrder(
						slot,
						faction,
						"PERSISTENT_STUCK_TARGET_CHANGED",
						m_LastChangedBase);
				}
			}
			else if (!m_OrderPlanner.IsOrderValid(slot, faction))
			{
				SCR_CampaignMilitaryBaseComponent excludedTarget = m_LastChangedBase;
				// The old attack order is invalid, but its newly friendly base can
				// be selected again by the ordinary planner as an area security task.
				if (oldTarget && oldTarget == excludedTarget && slot.GetTargetKind() == AICF_EOrderTargetKind.BASE
					&& slot.GetRole() == AICF_EGroupRole.ATTACK && slot.GetDecisionAuthority() == AICF_EStrategicDecisionAuthority.AI_COMMANDER
					&& oldTarget.GetFaction() == faction && !oldTarget.IsHQ() && oldTarget.GetType() == SCR_ECampaignBaseType.BASE
					&& oldTarget.GetSpawnPoint())
				{
					int ownerChange = m_aPendingOwnerChangedBases.Find(oldTarget);
					if (ownerChange >= 0 && m_aPendingOwnerChangeOldOwners[ownerChange] != faction.GetFactionKey()
						&& m_aPendingOwnerChangeNewOwners[ownerChange] == faction.GetFactionKey())
						excludedTarget = null;
				}

				reassigned = AssignFactionStrategicOrder(
						slot,
						faction,
						"BASE_OWNER_CHANGED",
						excludedTarget);
			}
			else
			{
				reassigned = ReconcileFactionStrategicOrder(
					slot,
					faction,
					"BASE_OWNER_CHANGED");
			}

			if (reassigned)
			{
				if (oldTarget && slot.GetTargetBase() != oldTarget)
				{
					m_bObservedRetarget = true;
					int retargetLatencyMs = AICF_Stage1Diagnostics.GetElapsedMs() - m_iLastCaptureAtMs;
					if (retargetLatencyMs <= 2 * m_Config.GetCommanderIntervalMs())
						m_bObservedRetargetWithinDeadline = true;
					else
						AICF_Stage1Diagnostics.Error(
							"RETARGET_DEADLINE_MISSED",
							string.Format("faction=%1 slot=%2 latency_ms=%3", faction.GetFactionKey(), slot.GetSlotId(), retargetLatencyMs));
				}
			}
		}
	}

	protected void RecordPendingOwnerChange(
		SCR_CampaignMilitaryBaseComponent base,
		FactionKey oldOwner,
		FactionKey newOwner)
	{
		if (!base)
			return;

		int pendingIndex = m_aPendingOwnerChangedBases.Find(base);
		if (pendingIndex >= 0)
		{
			// Preserve the first owner and update only the net new owner. A rapid
			// capture-and-recapture back to the original owner therefore cancels loss.
			m_aPendingOwnerChangeNewOwners[pendingIndex] = newOwner;
			return;
		}
		m_aPendingOwnerChangedBases.Insert(base);
		m_aPendingOwnerChangeOldOwners.Insert(oldOwner);
		m_aPendingOwnerChangeNewOwners.Insert(newOwner);
	}

	protected bool IsDefendLossResponseRelevant(
		AICF_GroupSlot slot,
		SCR_CampaignMilitaryBaseComponent lostBase)
	{
		if (!slot || !lostBase)
			return false;

		SCR_CampaignMilitaryBaseComponent defendedBase = slot.GetTargetBase();
		if (!defendedBase || defendedBase == lostBase)
			return true;

		int defendedNodeId = m_ObjectiveGraph.FindNodeId(defendedBase);
		int lostNodeId = m_ObjectiveGraph.FindNodeId(lostBase);
		if (defendedNodeId < 0 || lostNodeId < 0)
			return false;

		AICF_ObjectiveNode defendedNode = m_ObjectiveGraph.GetNode(defendedNodeId);
		AICF_ObjectiveNode lostNode = m_ObjectiveGraph.GetNode(lostNodeId);
		return (defendedNode && defendedNode.GetOutgoingNodeIds().Contains(lostNodeId)) ||
			(lostNode && lostNode.GetOutgoingNodeIds().Contains(defendedNodeId));
	}

	protected void OnPlayerConnected(int playerId)
	{
		if (m_bStopped)
			return;

		GetGame().GetCallqueue().CallLater(TryLogPlayerJoined, PLAYER_FACTION_RETRY_MS, false, playerId, 0);
	}

	protected void TryLogPlayerJoined(int playerId, int attempt)
	{
		if (m_bStopped)
			return;

		SCR_FactionManager factionManager = SCR_FactionManager.Cast(GetGame().GetFactionManager());
		Faction faction;
		if (factionManager)
			faction = factionManager.GetPlayerFaction(playerId);

		FactionKey stableFactionKey;
		if (faction)
			stableFactionKey = m_ContentProfile.GetStableFactionKey(faction.GetFactionKey());
		if (faction && (stableFactionKey == "US" || stableFactionKey == "USSR"))
		{
			m_bObservedPlayerJoin = true;
			m_sObservedPlayerFaction = stableFactionKey;
			AICF_Stage1Diagnostics.Info(
				"PLAYER_JOINED",
				string.Format("player=%1 faction=%2", playerId, stableFactionKey));
			return;
		}

		attempt++;
		if (attempt < MAX_PLAYER_FACTION_ATTEMPTS)
			GetGame().GetCallqueue().CallLater(TryLogPlayerJoined, PLAYER_FACTION_RETRY_MS, false, playerId, attempt);
	}

	protected void TryLogInitialSpawnQueueSettled()
	{
		if (m_bInitialSpawnQueueSettled || !Replication.IsServer() || !m_Campaign || !m_Campaign.IsMaster() || !m_USState || !m_USSRState)
			return;
		if (!m_USState.IsInitialSpawnQueueSettled() || !m_USSRState.IsInitialSpawnQueueSettled())
			return;
		// Отдельный bootstrap barrier только для платного строительства.
		// ROSTER_READY требует одновременно READY всех предусмотренных сценарием slots.
		m_bInitialSpawnQueueSettled = true;
		AICF_Stage1Diagnostics.Info("INITIAL_SPAWN_QUEUE_SETTLED",
			string.Format("authority=server_master us_slots=%1 ussr_slots=%2 us_states=%3 ussr_states=%4 roster_ready=%5 construction_only=1",
				m_USState.GetSlotCount(), m_USSRState.GetSlotCount(),
				m_USState.DescribeInitialSpawnQueueStates(), m_USSRState.DescribeInitialSpawnQueueStates(), m_bRosterReady));
	}

	protected void TryLogRosterReady()
	{
		if (m_bRosterReady || !m_USState || !m_USSRState)
			return;

		if (m_USState.CountSlotsByState(AICF_EGroupSlotState.READY) != m_USState.GetExpectedSlotCount() ||
			m_USSRState.CountSlotsByState(AICF_EGroupSlotState.READY) != m_USSRState.GetExpectedSlotCount())
			return;

		m_bRosterReady = true;
		// false/false is the replicated pre-ready/stopped sentinel. Publish the
		// immutable authority only when all configured asynchronous slots are READY.
		m_Campaign.AICF_SetAICommanderState(
			m_CommandAuthorityPolicy.IsAICommanderEnabled("US"),
			m_CommandAuthorityPolicy.IsAICommanderEnabled("USSR"));
		AICF_Stage1Diagnostics.Info(
			"ROSTER_READY",
			string.Format(
				"us_groups=%1 ussr_groups=%2 us_attack=%3 us_defend=%4 us_reserve=%5 ussr_attack=%6 ussr_defend=%7 ussr_reserve=%8",
				m_USState.CountSlotsByState(AICF_EGroupSlotState.READY),
				m_USSRState.CountSlotsByState(AICF_EGroupSlotState.READY),
				m_USState.CountSlotsByRole(AICF_EGroupRole.ATTACK),
				m_USState.CountSlotsByRole(AICF_EGroupRole.DEFEND),
				m_USState.CountSlotsByRole(AICF_EGroupRole.RESERVE),
				m_USSRState.CountSlotsByRole(AICF_EGroupRole.ATTACK),
				m_USSRState.CountSlotsByRole(AICF_EGroupRole.DEFEND),
				m_USSRState.CountSlotsByRole(AICF_EGroupRole.RESERVE)));
	}

	protected void Heartbeat()
	{
		if (m_bStopped || !m_Campaign || !m_Campaign.IsRunning())
			return;

		AICF_Stage1Diagnostics.Info(
			"HEARTBEAT",
			string.Format(
				"state=RUNNING us_tickets=%1 ussr_tickets=%2 us_combat_groups=%3 ussr_combat_groups=%4 managed_agents=%5",
				m_USState.GetTickets(),
				m_USSRState.GetTickets(),
				m_USState.CountSlotsByState(AICF_EGroupSlotState.READY),
				m_USSRState.CountSlotsByState(AICF_EGroupSlotState.READY),
				CountManagedAgents()));
		SyncStage4State();

		int pendingOrderRepairs = CountPendingOrderRepairs();
		int unaccountedOrderRepairs = AuditOrderRepairAccounting(
			"HEARTBEAT",
			pendingOrderRepairs);
		int stuckAttempted;
		int stuckRouteConfirmed;
		int stuckMovementOnly;
		int stuckRegressed;
		int stuckFailed;
		int stuckSuperseded;
		int stuckIssueFailed;
		int stuckPending;
		int stuckUnaccounted = AuditStuckRecoveryAccounting(
			"HEARTBEAT",
			stuckAttempted,
			stuckRouteConfirmed,
			stuckMovementOnly,
			stuckRegressed,
			stuckFailed,
			stuckSuperseded,
			stuckIssueFailed,
			stuckPending);
		string stuckAccountingLine = string.Format(
			" stuck_attempted=%1 stuck_route_confirmed=%2 stuck_movement_only=%3 stuck_regressed=%4",
			stuckAttempted,
			stuckRouteConfirmed,
			stuckMovementOnly,
			stuckRegressed);
		stuckAccountingLine += string.Format(
			" stuck_failed=%1 stuck_superseded=%2 stuck_issue_failed=%3 stuck_pending=%4",
			stuckFailed,
			stuckSuperseded,
			stuckIssueFailed,
			stuckPending);
		stuckAccountingLine += string.Format(
			" stuck_unaccounted=%1 stuck_accounting_balanced=%2",
			stuckUnaccounted,
			stuckUnaccounted == 0);
		AICF_Stage2Diagnostics.Info(
			"RELIABILITY_HEARTBEAT",
			string.Format(
				"audits=%1 order_repair_attempted=%2 order_repair_confirmed=%3 order_repair_failed=%4 order_repair_superseded=%5",
					m_iLifecycleAudits,
					m_iOrderRecoveryAttempts,
					m_iOrderRecoveries,
					m_iOrderRecoveryFailures,
					m_iOrderRecoverySuperseded) + string.Format(
				" order_repair_pending=%1 order_repair_unaccounted=%2 accounting_balanced=%3",
					pendingOrderRepairs,
					unaccountedOrderRepairs,
					unaccountedOrderRepairs == 0) + string.Format(
				" handoff_verified=%1 handoff_failed=%2 stuck_detected=%3 stuck_recovered=%4 stuck_field_holds=%5 duplicate_spawns_prevented=%6 concurrent_spawns=%7 managed_agents=%8",
					m_iOrderBindingVerifications,
					m_iOrderBindingVerificationFailures,
					m_iStuckDetections,
					m_iStuckRecoveries,
				m_iStuckFieldHolds,
				m_iDuplicateSpawnsPrevented,
				CountConcurrentReplacementSpawns(),
				CountManagedAgents()) + stuckAccountingLine);

		int usReservedVehicles;
		int ussrReservedVehicles;
		int usSpawnedVehicles;
		int ussrSpawnedVehicles;
		int usWorldPool;
		int ussrWorldPool;
		int usCapHeld;
		int ussrCapHeld;
		int usReleasePending;
		int ussrReleasePending;
		int usFailedClosed;
		int ussrFailedClosed;
		int usRetainedPhysical;
		int ussrRetainedPhysical;
		if (m_VehicleCoordinator)
		{
			usReservedVehicles = m_VehicleCoordinator.GetReservedCount("US");
			ussrReservedVehicles = m_VehicleCoordinator.GetReservedCount("USSR");
			usSpawnedVehicles = m_VehicleCoordinator.GetSpawnedCount("US");
			ussrSpawnedVehicles = m_VehicleCoordinator.GetSpawnedCount("USSR");
			usWorldPool = m_VehicleCoordinator.GetWorldPoolCount("US");
			ussrWorldPool = m_VehicleCoordinator.GetWorldPoolCount("USSR");
			usCapHeld = m_VehicleCoordinator.GetCapHeldCount("US");
			ussrCapHeld = m_VehicleCoordinator.GetCapHeldCount("USSR");
			usReleasePending = m_VehicleCoordinator.GetReleasePendingCount("US");
			ussrReleasePending = m_VehicleCoordinator.GetReleasePendingCount("USSR");
			usFailedClosed = m_VehicleCoordinator.GetFailedClosedCount("US");
			ussrFailedClosed = m_VehicleCoordinator.GetFailedClosedCount("USSR");
			usRetainedPhysical = m_VehicleCoordinator.GetRetainedPhysicalCount("US");
			ussrRetainedPhysical = m_VehicleCoordinator.GetRetainedPhysicalCount("USSR");
		}
		int managedGroups = CountManagedGroups();
		int managedAgents = CountManagedAgents();
		int managedWaypoints = CountManagedWaypoints();
		int trackedEntities = managedGroups + managedAgents + managedWaypoints +
			usSpawnedVehicles + ussrSpawnedVehicles + usWorldPool + ussrWorldPool +
			usRetainedPhysical + ussrRetainedPhysical;
		string forceHeartbeatLine = string.Format(
			"managed_groups=%1 managed_agents=%2 managed_waypoints=%3 tracked_entities=%4 us_active=%5 us_reserved=%6 us_world_pool=%7 ussr_active=%8 ussr_reserved=%9",
			managedGroups,
			managedAgents,
			managedWaypoints,
			trackedEntities,
			usSpawnedVehicles,
			usReservedVehicles,
			usWorldPool,
			ussrSpawnedVehicles,
			ussrReservedVehicles);
		forceHeartbeatLine += string.Format(
			" ussr_world_pool=%1 vehicle_cap=%2 us_cap_held=%3 us_release_pending=%4 us_failed_closed=%5 us_retained_physical=%6",
			ussrWorldPool,
			m_Stage3Config.GetMaxVehiclesPerFaction(),
			usCapHeld,
			usReleasePending,
			usFailedClosed,
			usRetainedPhysical);
		forceHeartbeatLine += string.Format(
			" ussr_cap_held=%1 ussr_release_pending=%2 ussr_failed_closed=%3 ussr_retained_physical=%4",
			ussrCapHeld,
			ussrReleasePending,
			ussrFailedClosed,
			ussrRetainedPhysical);
		if (!m_VehicleCoordinator)
			AICF_Stage35Diagnostics.Info("FORCE_HEARTBEAT", forceHeartbeatLine);
		EmitStage35FactionActivity(m_USState, m_USFaction);
		EmitStage35FactionActivity(m_USSRState, m_USSRFaction);

		if (m_VehicleCoordinator)
		{
			m_VehicleCoordinator.Heartbeat(
				managedGroups,
				managedAgents,
				managedWaypoints,
				trackedEntities);
		}
	}

	protected void EmitStage35FactionActivity(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction)
	{
		if (!factionState || !faction)
			return;

		SCR_CampaignMilitaryBaseComponent mainBase = faction.GetMainBase();
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;

			SCR_AIGroup group = slot.GetGroup();
			IEntity leader = AICF_GroupRuntime.ResolveAliveLeader(group);
			int alive = AICF_GroupRuntime.CountAliveAgents(group);
			float distanceToMobMeters = -1.0;
			bool atMob;
			if (leader && mainBase && mainBase.GetOwner())
			{
				distanceToMobMeters = Math.Sqrt(vector.DistanceSqXZ(
					leader.GetOrigin(),
					mainBase.GetOwner().GetOrigin()));
				atMob = distanceToMobMeters <= STUCK_WATCHDOG_IGNORE_RADIUS_METERS;
			}

			AICF_VehicleSlotView vehicleView;
			if (m_VehicleCoordinator)
				vehicleView = m_VehicleCoordinator.GetSlotView(slot);
			string vehicleState = "NONE";
			int physicalVehicleMembers = AICF_GroupRuntime.CountAliveAgentsInAnyVehicle(group);
			bool vehicleLifecycle;
			bool vehicleWaypoint;
			bool infantryWaypoint = IsWaypointBoundToGroup(slot.GetGroup(), slot.GetWaypoint());
			if (vehicleView)
			{
				vehicleState = vehicleView.GetPhase();
				vehicleLifecycle = IsBoundedVehicleLifecycle(vehicleView);
				vehicleWaypoint = vehicleView.GetVehicleWaypoint() &&
					IsWaypointBoundToGroup(slot.GetGroup(), vehicleView.GetVehicleWaypoint());
			}

			string allowedIdleReason = "NONE";
			if (slot.GetState() == AICF_EGroupSlotState.SPAWNING ||
				slot.GetState() == AICF_EGroupSlotState.WAITING)
			{
				allowedIdleReason = "SAFE_SPAWN_OR_ROSTER_RECOVERY";
			}
			else
			{
				bool safeSpawnWait = IsSafeVehicleSpawnWait(vehicleView);
				allowedIdleReason = ResolveAllowedIdleReason(
					slot,
					mainBase,
					vehicleLifecycle,
					safeSpawnWait);
			}

			bool hasMeaningfulTask = HasMeaningfulTask(slot, vehicleView);
			int mobPresenceMs = slot.GetUnexplainedMobIdleAgeMs();
			bool restorePending = false;
			string vehicleFailureReason = "NONE";
			string vehicleTerminalReason = "NONE";
			string vehicleOperationId = "NONE";
			int rosterCount;
			if (group)
				rosterCount = group.GetAgentsCount();
			if (vehicleView)
			{
				restorePending = vehicleView.IsRestorePending();
				vehicleFailureReason = vehicleView.GetFailureReason();
				vehicleTerminalReason = vehicleView.GetTerminalReason();
				if (!vehicleView.GetOperationId().IsEmpty())
					vehicleOperationId = vehicleView.GetOperationId();
			}
			string slotActivityLine = string.Format(
				"faction=%1 slot=%2 numeric_slot=%3 state=%4 role=%5 posture=%6 alive=%7 target=%8 infantry_waypoint=%9",
				faction.GetFactionKey(),
				slot.GetSlotKey(),
				slot.GetSlotId(),
				AICF_Stage1Diagnostics.StateToString(slot.GetState()),
				AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
				slot.GetOperationalPosture(),
				alive,
				AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase()),
				infantryWaypoint);
			slotActivityLine += string.Format(
				" vehicle_waypoint=%1 vehicle_state=%2 physical_vehicle_members=%3 at_mob=%4 distance_to_mob_m=%5 meaningful_task=%6 allowed_idle_reason=%7 mob_presence_ms=%8",
				vehicleWaypoint,
				vehicleState,
				physicalVehicleMembers,
				atMob,
				distanceToMobMeters,
				hasMeaningfulTask,
				allowedIdleReason,
				mobPresenceMs);
			slotActivityLine += string.Format(
				" taskless_age_ms=%1 restore_pending=%2 vehicle_failure_reason=%3 vehicle_terminal_reason=%4 idle_suppression=%5",
				slot.GetMeaningfulTaskLostAgeMs(),
				restorePending,
				vehicleFailureReason,
				vehicleTerminalReason,
				slot.GetMobIdleSuppressionReason());
			slotActivityLine += string.Format(
				" group=%1 group_generation=%2 roster=%3 assignment_revision=%4 base_revision=%5 operation_id=%6",
				GroupKey(group),
				slot.GetSpawnGeneration(),
				rosterCount,
				slot.GetStrategicAssignmentRevision(),
				m_iStrategicBaseRevision,
				vehicleOperationId);
			slotActivityLine += string.Format(" preset_destination_wait=%1", vehicleView && vehicleView.IsPresetDestinationWait());
			slotActivityLine += string.Format(" native_vehicle_combat=%1", vehicleView && vehicleView.HasNativeCombatTask());
			slotActivityLine += string.Format(" native_tactical_actor_task=%1", vehicleView && vehicleView.HasTacticalActorTask());
			bool internalTask = AICF_PlayerMobHoldPolicy.HasCurrentInternalTask(slot, mainBase, STUCK_WATCHDOG_IGNORE_RADIUS_METERS);
			bool egressAtMob = atMob;
			float egressMemberDistance;
			int egressAliveMembers;
			int egressInsideMembers;
			if (mainBase && mainBase.GetOwner() && TryObserveGroupMobEnvelope(group, mainBase.GetOwner().GetOrigin(), egressMemberDistance, egressAliveMembers, egressInsideMembers))
				egressAtMob = egressInsideMembers > 0;
			slotActivityLine += string.Format(" internal_task=%1 egress_required=%2", internalTask, egressAtMob && allowedIdleReason == "NONE" && !internalTask);
			AICF_Stage35Diagnostics.Info("SLOT_ACTIVITY", slotActivityLine);
		}
	}

	protected void EvaluateVictory()
	{
		if (m_bStopped || !m_VictorySystem)
			return;

		AICF_ObjectiveGraph victoryGraph;
		if (!m_bGraphRebuildNeeded && !m_bReplanScheduled)
			victoryGraph = m_ObjectiveGraph;
		m_VictorySystem.ReportReadiness(m_ObjectiveGraph, m_USState, m_USSRState,
			m_bGraphRebuildNeeded, m_bReplanScheduled);
		m_VictorySystem.EvaluateAndEnd(m_Campaign, m_USState, m_USSRState, victoryGraph);
	}

	protected void FinalizeResult()
	{
		if (m_bStopped || m_bResultLogged)
			return;

		FactionKey expectedPlayerFaction = m_Config.GetExpectedPlayerFaction();
		bool playerFactionValid = true;
		if (m_Config.GetRequirePlayerForResult())
		{
			playerFactionValid = m_bObservedPlayerJoin;
			if (!expectedPlayerFaction.IsEmpty())
				playerFactionValid = m_sObservedPlayerFaction == expectedPlayerFaction;
		}

		bool success = m_bRosterReady &&
			m_bObservedCapture &&
			m_bObservedRetarget &&
			m_bObservedRetargetWithinDeadline &&
			m_bObservedReinforcement &&
			m_bObservedTicketDebit &&
			playerFactionValid &&
			m_ReinforcementSystem.HasRejectedUnsafeSite() &&
			!AICF_Stage1Diagnostics.HasErrors() &&
			!AICF_Stage2Diagnostics.HasErrors() &&
			!AICF_Stage35Diagnostics.HasErrors() &&
			!AICF_Stage3Diagnostics.HasErrors() &&
			!AICF_Stage4Diagnostics.HasErrors();

		int pendingOrderRepairs = CountPendingOrderRepairs();
		int unaccountedOrderRepairs = AuditOrderRepairAccounting(
			"MATCH_SUMMARY",
			pendingOrderRepairs);
		if (unaccountedOrderRepairs != 0)
			success = false;
		int stuckAttempted;
		int stuckRouteConfirmed;
		int stuckMovementOnly;
		int stuckRegressed;
		int stuckFailed;
		int stuckSuperseded;
		int stuckIssueFailed;
		int stuckPending;
		int stuckUnaccounted = AuditStuckRecoveryAccounting(
			"MATCH_SUMMARY",
			stuckAttempted,
			stuckRouteConfirmed,
			stuckMovementOnly,
			stuckRegressed,
			stuckFailed,
			stuckSuperseded,
			stuckIssueFailed,
			stuckPending);
		if (stuckUnaccounted != 0)
			success = false;
		string stuckAccountingLine = string.Format(
			" stuck_attempted=%1 stuck_route_confirmed=%2 stuck_movement_only=%3 stuck_regressed=%4",
			stuckAttempted,
			stuckRouteConfirmed,
			stuckMovementOnly,
			stuckRegressed);
		stuckAccountingLine += string.Format(
			" stuck_failed=%1 stuck_superseded=%2 stuck_issue_failed=%3 stuck_pending=%4",
			stuckFailed,
			stuckSuperseded,
			stuckIssueFailed,
			stuckPending);
		stuckAccountingLine += string.Format(
			" stuck_unaccounted=%1 stuck_accounting_balanced=%2",
			stuckUnaccounted,
			stuckUnaccounted == 0);
		AICF_Stage2Diagnostics.Info(
			"MATCH_RELIABILITY_SUMMARY",
			string.Format(
				"audits=%1 order_repair_attempted=%2 order_repair_confirmed=%3 order_repair_failed=%4 order_repair_superseded=%5",
					m_iLifecycleAudits,
					m_iOrderRecoveryAttempts,
					m_iOrderRecoveries,
					m_iOrderRecoveryFailures,
					m_iOrderRecoverySuperseded) + string.Format(
				" order_repair_pending=%1 order_repair_unaccounted=%2 accounting_balanced=%3",
					pendingOrderRepairs,
					unaccountedOrderRepairs,
					unaccountedOrderRepairs == 0) + string.Format(
				" handoff_verified=%1 handoff_failed=%2 stuck_detected=%3 stuck_recovered=%4 stuck_field_holds=%5 duplicate_spawns_prevented=%6 errors=%7",
					m_iOrderBindingVerifications,
					m_iOrderBindingVerificationFailures,
					m_iStuckDetections,
				m_iStuckRecoveries,
				m_iStuckFieldHolds,
				m_iDuplicateSpawnsPrevented,
				AICF_Stage2Diagnostics.HasErrors()) + stuckAccountingLine);

		m_bResultLogged = true;
		AICF_Stage1Diagnostics.Result(
			success,
			string.Format(
				"winner=%1 roster=%2 capture=%3 retarget=%4 retarget_deadline=%5 reinforcement=%6 ticket_debit=%7 player_faction=%8 unsafe_spawn_rejected=%9",
				m_VictorySystem.GetWinnerKey(),
				m_bRosterReady,
				m_bObservedCapture,
				m_bObservedRetarget,
				m_bObservedRetargetWithinDeadline,
				m_bObservedReinforcement,
				m_bObservedTicketDebit,
				m_sObservedPlayerFaction,
				m_ReinforcementSystem.HasRejectedUnsafeSite()));
		Stop(false);
	}

	protected int AuditOrderRepairAccounting(string trigger, int pendingCount)
	{
		int terminalCount = m_iOrderRecoveries + m_iOrderRecoveryFailures +
			m_iOrderRecoverySuperseded;
		int unaccounted = m_iOrderRecoveryAttempts - terminalCount - pendingCount;
		if (unaccounted != 0 && unaccounted != m_iLastOrderRepairAccountingDelta)
		{
			AICF_Stage2Diagnostics.Error(
				"ORDER_REPAIR_ACCOUNTING_INVARIANT_FAILED",
				string.Format(
					"trigger=%1 attempted=%2 confirmed=%3 failed=%4 superseded=%5 pending=%6 unaccounted=%7 invariant=attempted_equals_confirmed_plus_failed_plus_superseded_plus_pending",
					trigger,
					m_iOrderRecoveryAttempts,
					m_iOrderRecoveries,
					m_iOrderRecoveryFailures,
					m_iOrderRecoverySuperseded,
					pendingCount,
					unaccounted));
		}
		else if (unaccounted == 0 && m_iLastOrderRepairAccountingDelta != 0)
		{
			AICF_Stage2Diagnostics.Info(
				"ORDER_REPAIR_ACCOUNTING_RESTORED",
				string.Format(
					"trigger=%1 attempted=%2 confirmed=%3 failed=%4 superseded=%5 pending=%6 unaccounted=0",
					trigger,
					m_iOrderRecoveryAttempts,
					m_iOrderRecoveries,
					m_iOrderRecoveryFailures,
					m_iOrderRecoverySuperseded,
					pendingCount));
		}

		m_iLastOrderRepairAccountingDelta = unaccounted;
		return unaccounted;
	}

	protected int AuditStuckRecoveryAccounting(
		string trigger,
		out int attempted,
		out int routeConfirmed,
		out int movementOnly,
		out int regressed,
		out int failed,
		out int superseded,
		out int issueFailed,
		out int pending)
	{
		attempted = 0;
		routeConfirmed = 0;
		movementOnly = 0;
		regressed = 0;
		failed = 0;
		superseded = 0;
		issueFailed = 0;
		pending = 0;
		AccumulateFactionStuckRecoveryAccounting(
			m_USState,
			attempted,
			routeConfirmed,
			movementOnly,
			regressed,
			failed,
			superseded,
			issueFailed,
			pending);
		AccumulateFactionStuckRecoveryAccounting(
			m_USSRState,
			attempted,
			routeConfirmed,
			movementOnly,
			regressed,
			failed,
			superseded,
			issueFailed,
			pending);
		int terminal = routeConfirmed + movementOnly + regressed + failed +
			superseded + issueFailed;
		int unaccounted = attempted - terminal - pending;
		if (unaccounted != 0 &&
			unaccounted != m_iLastStuckRecoveryAccountingDelta)
		{
			string details = string.Format(
				"trigger=%1 attempted=%2 route_confirmed=%3 movement_only=%4 regressed=%5",
				trigger,
				attempted,
				routeConfirmed,
				movementOnly,
				regressed);
			details += string.Format(
				" failed=%1 superseded=%2 issue_failed=%3 pending=%4 unaccounted=%5",
				failed,
				superseded,
				issueFailed,
				pending,
				unaccounted);
			details += " invariant=attempted_equals_all_terminal_outcomes_plus_pending";
			AICF_Stage2Diagnostics.Error(
				"STUCK_RECOVERY_ACCOUNTING_INVARIANT_FAILED",
				details);
		}
		else if (unaccounted == 0 && m_iLastStuckRecoveryAccountingDelta != 0)
		{
			AICF_Stage2Diagnostics.Info(
				"STUCK_RECOVERY_ACCOUNTING_RESTORED",
				string.Format(
					"trigger=%1 attempted=%2 route_confirmed=%3 pending=%4 unaccounted=0",
					trigger,
					attempted,
					routeConfirmed,
					pending));
		}
		m_iLastStuckRecoveryAccountingDelta = unaccounted;
		return unaccounted;
	}

	protected void AccumulateFactionStuckRecoveryAccounting(
		AICF_FactionState factionState,
		inout int attempted,
		inout int routeConfirmed,
		inout int movementOnly,
		inout int regressed,
		inout int failed,
		inout int superseded,
		inout int issueFailed,
		inout int pending)
	{
		if (!factionState)
			return;
		for (int slotId; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;
			attempted += slot.GetStuckRecoveryAttemptedTotal();
			routeConfirmed += slot.GetStuckRecoveryRouteConfirmedTotal();
			movementOnly += slot.GetStuckRecoveryMovementOnlyTotal();
			regressed += slot.GetStuckRecoveryRegressedTotal();
			failed += slot.GetStuckRecoveryFailedTotal();
			superseded += slot.GetStuckRecoverySupersededTotal();
			issueFailed += slot.GetStuckRecoveryIssueFailedTotal();
			if (slot.HasPendingStuckRecoveryEvidence())
				pending++;
		}
	}

	protected int CountPendingOrderRepairs()
	{
		return CountFactionPendingOrderRepairs(m_USState) +
			CountFactionPendingOrderRepairs(m_USSRState);
	}

	protected int CountFactionPendingOrderRepairs(AICF_FactionState factionState)
	{
		if (!factionState)
			return 0;

		int pendingCount;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot.HasPendingOrderRecovery() &&
				slot.PendingOrderRecoveryCountsAsReliabilityAttempt())
			{
				pendingCount++;
			}
		}
		return pendingCount;
	}

	protected int CountManagedAgents()
	{
		int returning;
		if (m_VehicleCrewReturn) returning = m_VehicleCrewReturn.CountAgents();
		return CountFactionAgents(m_USState) + CountFactionAgents(m_USSRState) + returning;
	}

	protected int CountManagedGroups()
	{
		return CountFactionGroups(m_USState) + CountFactionGroups(m_USSRState);
	}

	protected int CountFactionGroups(AICF_FactionState factionState)
	{
		if (!factionState)
			return 0;

		int count;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot.GetGroup())
				count++;
		}
		return count;
	}

	protected int CountManagedWaypoints()
	{
		return CountFactionManagedWaypoints(m_USState) +
			CountFactionManagedWaypoints(m_USSRState);
	}

	protected int CountFactionManagedWaypoints(AICF_FactionState factionState)
	{
		if (!factionState)
			return 0;

		int count;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;
			if (slot.GetWaypoint())
				count++;
			AICF_VehicleSlotView vehicleView;
			if (m_VehicleCoordinator)
				vehicleView = m_VehicleCoordinator.GetSlotView(slot);
			if (vehicleView && vehicleView.GetVehicleWaypoint())
				count++;
		}
		return count;
	}

	protected int CountProjectedManagedAgentsForSpawn(AICF_GroupSlot pendingSlot)
	{
		int recruits;
		if (m_InfantryRecruitment)
			recruits = m_InfantryRecruitment.CountPendingAgents();
		int returning;
		if (m_VehicleCrewReturn) returning = m_VehicleCrewReturn.CountAgents();
		return CountProjectedFactionAgents(m_USState, pendingSlot) +
			CountProjectedFactionAgents(m_USSRState, pendingSlot) + recruits + returning;
	}

	protected int CountProjectedFactionAgents(
		AICF_FactionState factionState,
		AICF_GroupSlot pendingSlot)
	{
		if (!factionState)
			return 0;

		int count;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;

			SCR_AIGroup group = slot.GetGroup();
			int actualAgents;
			if (group)
				actualAgents = group.GetAgentsCount();
			if (slot == pendingSlot || slot.GetState() == AICF_EGroupSlotState.SPAWNING)
			{
				// A partially materialized roster still owns its complete configured
				// capacity reservation. Never undercount an invalid oversized group.
				count += Math.Max(actualAgents, slot.GetDesiredSize());
			}
			else
			{
				count += actualAgents;
			}
		}

		return count;
	}

	protected int CountFactionAgents(AICF_FactionState factionState)
	{
		if (!factionState)
			return 0;

		int count;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (slot && slot.GetGroup())
				count += slot.GetGroup().GetAgentsCount();
		}

		return count;
	}

	protected void SyncTickets()
	{
		if (m_Campaign && m_USState && m_USSRState)
			m_Campaign.AICF_SetTickets(m_USState.GetTickets(), m_USSRState.GetTickets());
	}

	protected void SyncStage4State()
	{
		if (!m_Campaign || !m_Stage4Config)
			return;
		if (!m_EconomySystem || !m_USFaction || !m_USSRFaction)
		{
			m_Campaign.AICF_SetStage4State(
				false,
				0, 0, 0, 0, 0,
				0, 0, 0, 0, 0);
			return;
		}

		m_Campaign.AICF_SetStage4State(
			true,
			m_EconomySystem.GetTotalSupplies(m_USFaction),
			m_EconomySystem.GetConnectedSupplies(m_USFaction),
			m_EconomySystem.GetFactionTier(m_USFaction),
			m_EconomySystem.GetPendingRequestCount("US"),
			m_EconomySystem.GetShipmentCount("US"),
			m_EconomySystem.GetTotalSupplies(m_USSRFaction),
			m_EconomySystem.GetConnectedSupplies(m_USSRFaction),
			m_EconomySystem.GetFactionTier(m_USSRFaction),
			m_EconomySystem.GetPendingRequestCount("USSR"),
			m_EconomySystem.GetShipmentCount("USSR"));
	}

	protected void SyncStrategicUIState()
	{
		if (!m_Campaign || !m_USState || !m_USSRState)
			return;

		m_Campaign.AICF_SetStrategicFactionState(
			false,
			BuildStrategicObjective(m_USState),
			BuildOrderTargets(m_USState, m_USFaction),
			BuildGroupSummary(m_USState, 0),
			BuildGroupSummary(m_USState, 1),
			BuildGroupSummary(m_USState, 2),
			BuildGroupSummary(m_USState, 3),
			BuildGroupSummary(m_USState, 4),
			BuildGroupSummary(m_USState, 5),
			BuildGroupSummary(m_USState, 6),
			BuildGroupSummary(m_USState, 7),
			BuildGroupSummary(m_USState, 8),
			BuildGroupSummary(m_USState, 9),
			m_USState.CountSlotsByState(AICF_EGroupSlotState.READY),
			CountFactionAgents(m_USState));
		m_Campaign.AICF_SetStrategicFactionState(
			true,
			BuildStrategicObjective(m_USSRState),
			BuildOrderTargets(m_USSRState, m_USSRFaction),
			BuildGroupSummary(m_USSRState, 0),
			BuildGroupSummary(m_USSRState, 1),
			BuildGroupSummary(m_USSRState, 2),
			BuildGroupSummary(m_USSRState, 3),
			BuildGroupSummary(m_USSRState, 4),
			BuildGroupSummary(m_USSRState, 5),
			BuildGroupSummary(m_USSRState, 6),
			BuildGroupSummary(m_USSRState, 7),
			BuildGroupSummary(m_USSRState, 8),
			BuildGroupSummary(m_USSRState, 9),
			m_USSRState.CountSlotsByState(AICF_EGroupSlotState.READY),
			CountFactionAgents(m_USSRState));
	}

	protected string BuildStrategicObjective(AICF_FactionState factionState)
	{
		if (!factionState)
			return "{AICF:AICF_UI_AWAITING_ORDERS_d367d918}";
		if (factionState.GetExpectedSlotCount() == 0)
			return "{AICF:AICF_UI_CoopObjective}";

		AICF_GroupSlot fallback;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot || !slot.IsCombatReady() || !slot.HasStrategicDestination() ||
				slot.IsAwaitingPlayerCommand() || slot.IsSystemHoldOrder())
				continue;
			if (slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
				return AICF_Localization.Format("{AICF:AICF_UI_MOVE_3b18d9be}", string.Format("%1", BuildPositionLabel(slot.GetTargetPosition())));
			if (!fallback)
				fallback = slot;
			if (slot.GetRole() == AICF_EGroupRole.ATTACK && slot.GetRoleIndex() == 0)
				return AICF_Localization.Format("{AICF:AICF_UI_ATTACK_efaa23f5}", string.Format("%1", BuildBaseLabel(slot.GetTargetBase())));
		}

		if (fallback)
		{
			if (fallback.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
				return AICF_Localization.Format("{AICF:AICF_UI_MOVE_3b18d9be}", string.Format("%1", BuildPositionLabel(fallback.GetTargetPosition())));
			return string.Format(
				"%1 %2",
				AICF_Localization.Code(AICF_Stage1Diagnostics.RoleToString(fallback.GetRole())),
				BuildBaseLabel(fallback.GetTargetBase()));
		}
		return "{AICF:AICF_UI_AWAITING_ORDERS_d367d918}";
	}

	protected string BuildGroupSummary(AICF_FactionState factionState, int slotId)
	{
		AICF_GroupSlot slot;
		if (factionState)
			slot = factionState.GetSlot(slotId);
		if (!slot)
			return string.Empty;

		int alive;
		if (slot.GetGroup())
			alive = AICF_GroupRuntime.CountAliveAgents(slot.GetGroup());
		AICF_EOrderTargetKind displayTargetKind = slot.GetTargetKind();
		vector displayTargetPosition = slot.GetTargetPosition();
		if (displayTargetKind == AICF_EOrderTargetKind.NONE &&
			slot.GetPlayerStrategicIntentTargetKind() ==
				AICF_EOrderTargetKind.POSITION)
		{
			displayTargetKind = AICF_EOrderTargetKind.POSITION;
			displayTargetPosition = slot.GetPlayerStrategicIntentTargetPosition();
		}
		string target = "NONE";
		if (displayTargetKind == AICF_EOrderTargetKind.POSITION)
			target = BuildPositionLabel(displayTargetPosition);
		else if (slot.GetTargetBase())
			target = BuildBaseLabel(slot.GetTargetBase());
		string vehiclePhase = "{AICF:AICF_UI_On_foot_dd408061}";
		if (m_VehicleCoordinator)
			vehiclePhase = m_VehicleCoordinator.GetSlotDisplayStatusText(slot);
		else
		{
			int inVehicle = AICF_GroupRuntime.CountAliveAgentsInAnyVehicle(slot.GetGroup());
			if (inVehicle > 0)
				vehiclePhase = AICF_Localization.Format("{AICF:AICF_UI_In_vehicle_2311c1b1}", string.Format("%1", inVehicle), string.Format("%1", alive));
		}
		string reinforcement = "-";
		string state = AICF_Stage1Diagnostics.StateToString(slot.GetState());
		if (slot.HasPendingOrderRecovery())
			state = "ORDER_RECOVERY";
		if (slot.IsAwaitingPlayerCommand())
			state = "AWAITING_PLAYER_COMMAND";
		if (slot.GetState() == AICF_EGroupSlotState.WAITING)
		{
			int remainingSeconds = Math.Max(
				0,
				(slot.GetReinforcementReadyAtMs() - System.GetTickCount() + 999) / 1000);
			reinforcement = AICF_Localization.Format("{AICF:AICF_UI_ETA_s_4980aff0}", string.Format("%1", remainingSeconds));
		}

		string summary = string.Format(
			"%1|%2|%3|%4|%5|%6|%7|%8",
			slot.GetDisplayName(),
			AICF_Stage1Diagnostics.RoleToString(slot.GetRole()),
			state,
			alive,
			target,
			slot.GetOperationalPosture(),
			vehiclePhase,
			reinforcement);
		summary += string.Format(
			"|%1|%2|%3|%4|%5|%6",
			DescribeUnitType(slot.GetUnitType()),
			slot.GetDesiredSize(),
			AICF_OrderTargetKind.ToString(displayTargetKind),
			Math.Round(displayTargetPosition[0]),
			Math.Round(displayTargetPosition[2]),
			slot.GetStrategicIntentRevision());
		summary += "|" + AICF_VehiclePresetSummary.Field(slot);
		return summary;
	}

	protected string BuildPositionLabel(vector position)
	{
		return AICF_Localization.Format(
			"{AICF:AICF_UI_MAP_POINT_7c6b2bff}",
			string.Format("%1", Math.Round(position[0])),
			string.Format("%1", Math.Round(position[2])));
	}

	protected string DescribeSlotTarget(AICF_GroupSlot slot)
	{
		if (!slot)
			return "NONE";
		if (slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
			return BuildPositionLabel(slot.GetTargetPosition());
		return AICF_Stage1Diagnostics.BaseKey(slot.GetTargetBase());
	}

	protected string DescribeUnitType(AICF_EGroupUnitType unitType)
	{
		switch (unitType)
		{
			case AICF_EGroupUnitType.INFANTRY: return "INFANTRY";
			case AICF_EGroupUnitType.MOTORIZED_LIGHT: return "MOTORIZED_LIGHT";
			case AICF_EGroupUnitType.MOTORIZED_TRUCK: return "MOTORIZED_TRUCK";
			case AICF_EGroupUnitType.MOTORIZED_ARMED_LIGHT: return "MOTORIZED_ARMED_LIGHT";
		}
		return "INFANTRY";
	}

	protected string BuildOrderTargets(
		AICF_FactionState factionState,
		SCR_CampaignFaction faction)
	{
		if (!factionState || !faction || !m_ObjectiveGraph || !m_OrderPlanner)
			return string.Empty;

		AICF_GroupSlot attackSlot;
		AICF_GroupSlot defendSlot;
		AICF_GroupSlot reserveSlot;
		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;
			if (!attackSlot && slot.GetRole() == AICF_EGroupRole.ATTACK)
				attackSlot = slot;
			else if (!defendSlot && slot.GetRole() == AICF_EGroupRole.DEFEND)
				defendSlot = slot;
			else if (!reserveSlot && slot.GetRole() == AICF_EGroupRole.RESERVE)
				reserveSlot = slot;
		}

		string result;
		for (int nodeId = 0; nodeId < m_ObjectiveGraph.GetNodeCount(); nodeId++)
		{
			AICF_ObjectiveNode node = m_ObjectiveGraph.GetNode(nodeId);
			SCR_CampaignMilitaryBaseComponent target;
			if (node)
				target = node.GetBase();
			if (!target)
				continue;

			if (attackSlot && m_OrderPlanner.IsStrategicTargetValid(attackSlot, faction, target))
			{
				if (!result.IsEmpty()) result += ";";
				result += string.Format(
					"%1~A~%2", target.GetCallsign(), BuildBaseLabel(target));
			}
			if (defendSlot && m_OrderPlanner.IsStrategicTargetValid(defendSlot, faction, target))
			{
				if (!result.IsEmpty()) result += ";";
				result += string.Format(
					"%1~D~%2", target.GetCallsign(), BuildBaseLabel(target));
			}
			if (reserveSlot && m_OrderPlanner.IsStrategicTargetValid(reserveSlot, faction, target))
			{
				if (!result.IsEmpty()) result += ";";
				result += string.Format(
					"%1~R~%2", target.GetCallsign(), BuildBaseLabel(target));
			}
		}
		return result;
	}

	protected string BuildBaseLabel(SCR_CampaignMilitaryBaseComponent base)
	{
		if (!base)
			return "NONE";
		string baseName = AICF_Localization.Key(base.GetBaseName());
		if (baseName.IsEmpty())
			baseName = AICF_Localization.Code("BASE");
		return string.Format("%1 [%2]", baseName, base.GetCallsign());
	}

	protected void Subscribe()
	{
		m_BaseSystem = SCR_MilitaryBaseSystem.GetInstance();
		if (m_BaseSystem)
			m_BaseSystem.GetOnBaseFactionChanged().Insert(OnBaseFactionChanged);

		m_Campaign.GetOnPlayerConnected().Insert(OnPlayerConnected);
		m_bSubscribed = true;
	}

	protected void CacheBaseOwners(array<SCR_CampaignMilitaryBaseComponent> bases)
	{
		m_aTrackedBases.Clear();
		m_aTrackedBaseOwners.Clear();
		foreach (SCR_CampaignMilitaryBaseComponent base : bases)
		{
			if (!base)
				continue;

			FactionKey ownerKey = "NONE";
			Faction owner = base.GetFaction();
			if (owner)
				ownerKey = owner.GetFactionKey();

			m_aTrackedBases.Insert(base);
			m_aTrackedBaseOwners.Insert(ownerKey);
		}
	}

	protected FactionKey GetCachedBaseOwner(SCR_CampaignMilitaryBaseComponent base)
	{
		int index = m_aTrackedBases.Find(base);
		if (index < 0 || index >= m_aTrackedBaseOwners.Count())
			return "NONE";

		return m_aTrackedBaseOwners[index];
	}

	protected void SetCachedBaseOwner(SCR_CampaignMilitaryBaseComponent base, FactionKey ownerKey)
	{
		int index = m_aTrackedBases.Find(base);
		if (index < 0)
		{
			m_aTrackedBases.Insert(base);
			m_aTrackedBaseOwners.Insert(ownerKey);
			return;
		}

		m_aTrackedBaseOwners[index] = ownerKey;
	}

	protected string GroupKey(SCR_AIGroup group)
	{
		return AICF_GroupRuntime.FormatEntityId(group);
	}

	protected string WaypointKey(AIWaypoint waypoint)
	{
		if (!waypoint)
			return "NONE";

		return waypoint.GetID().ToString();
	}

	protected void Fail(string eventName, string message)
	{
		if (m_bStopped)
			return;

		AICF_Stage1Diagnostics.Error(eventName, message);
		if (!m_bResultLogged)
		{
			m_bResultLogged = true;
			AICF_Stage1Diagnostics.Result(false, string.Format("reason=%1 detail=%2", eventName, message));
		}
		Stop(true);
	}

	// World teardown не даёт следующего Update: остановка служб нужна,
	// пока native entities и миры read-only equipment plans ещё существуют.
	void Shutdown()
	{
		Stop(false);
	}

	protected void Stop(bool cleanupEntities)
	{
		if (m_QuotaStartup) m_QuotaStartup.Cancel();
		m_QuotaStartup = null;
		if (m_bStopped)
			return;

		m_bStopped = true;
		if (m_DroppedWeaponFallSafety)
		{
			m_DroppedWeaponFallSafety.Stop();
			m_DroppedWeaponFallSafety = null;
		}
		if (GetGame())
		{
			AICF_AIWorldQuotaService quota = AICF_AIWorldQuotaService.GetAuthorityForWorld(GetGame().GetWorld());
			if (quota) quota.StopOwner(this);
		}
		if (m_ManagedObservers)
		{
			m_ManagedObservers.Stop();
			m_ManagedObservers = null;
		}
		if (m_Social)
		{
			m_Social.Stop();
			m_Social = null;
		}
		if (m_Loadouts)
		{
			m_Loadouts.Stop();
			m_Loadouts = null;
		}
		if (m_VehiclePresets)
		{
			m_VehiclePresets.Stop();
			m_VehiclePresets = null;
		}
		if (m_VehicleCrewReturn)
		{
			m_VehicleCrewReturn.Stop();
			m_VehicleCrewReturn = null;
		}
		if (m_Logistics)
		{
			m_Logistics.Stop();
			m_Logistics = null;
		}
		if (m_Construction)
		{
			m_Construction.Stop();
			m_Construction = null;
		}
		if (m_FIAGarrisons)
		{
			m_FIAGarrisons.Stop();
			m_FIAGarrisons = null;
		}
		if (m_FIAPatrols)
		{
			m_FIAPatrols.Stop();
			m_FIAPatrols = null;
		}
		if (m_BaseBuilders)
		{
			m_BaseBuilders.Stop();
			m_BaseBuilders = null;
		}
		ScriptCallQueue callqueue = GetGame().GetCallqueue();
		callqueue.Remove(Update);
		callqueue.Remove(CommanderTick);
		callqueue.Remove(ReliabilityTick);
		callqueue.Remove(Heartbeat);
		callqueue.Remove(ReplanAfterBaseChange);
		callqueue.Remove(TryLogPlayerJoined);
		callqueue.Remove(ProcessPendingPlayerPointOrders);
		m_bPlayerPointRetryScheduled = false;
		CancelPendingPlayerPointOrders("MATCH_UNAVAILABLE");
		if (m_Campaign)
			m_Campaign.AICF_SetAICommanderState(false, false);

		if (m_bSubscribed)
		{
			if (m_BaseSystem)
				m_BaseSystem.GetOnBaseFactionChanged().Remove(OnBaseFactionChanged);
			if (m_Campaign)
				m_Campaign.GetOnPlayerConnected().Remove(OnPlayerConnected);
			m_bSubscribed = false;
		}

		if (m_GroupMapMarkers)
		{
			m_GroupMapMarkers.Stop();
			m_GroupMapMarkers = null;
		}

		if (m_VehicleCoordinator)
		{
			m_VehicleCoordinator.StopWithFactionContexts(
				cleanupEntities,
				m_USState,
				m_USFaction,
				m_USSRState,
				m_USSRFaction);
			m_VehicleCoordinator = null;
		}

		if (m_InfantryRecruitment)
		{
			m_InfantryRecruitment.Stop();
			m_InfantryRecruitment = null;
		}
		if (m_EquipmentService)
		{
			m_EquipmentService.Stop();
			m_EquipmentService = null;
		}
		if (m_EconomySystem)
		{
			m_EconomySystem.Stop(m_USState, m_USFaction, m_USSRState, m_USSRFaction);
			m_EconomySystem = null;
		}

		ReleaseFactionGroups(m_USState, cleanupEntities);
		ReleaseFactionGroups(m_USSRState, cleanupEntities);
		m_aSpawnAuditGroups.Clear();
		m_aSpawnAuditLastLoggedAtMs.Clear();
		m_aSpawnObserverGenerations.Clear();
		m_aPlayerOrderIds.Clear();
		m_aPlayerOrderAtMs.Clear();
		if (s_ActiveController == this)
			s_ActiveController = null;
		m_BaseSystem = null;
	}

	protected void ReleaseFactionGroups(AICF_FactionState factionState, bool cleanupEntities)
	{
		if (!factionState)
			return;

		for (int slotId = 0; slotId < factionState.GetSlotCount(); slotId++)
		{
			AICF_GroupSlot slot = factionState.GetSlot(slotId);
			if (!slot)
				continue;
			slot.StopReplacementOriginObserver();

			SCR_AIGroup group = slot.GetGroup();
			if (group)
			{
				DetachSpawnObservers(group);
				m_ManagedAILODPolicy.Release(group);
				group.GetOnEmpty().Remove(OnGroupEmpty);
			}

			if (!cleanupEntities)
				continue;

			m_OrderPlanner.ClearOrder(slot);
			if (group)
				RplComponent.DeleteRplEntity(group, false);
			slot.Reset();
		}
	}

	bool ResolveVehiclePresetContext(SCR_PlayerController player, int slotId, out AICF_GroupSlot slot, out SCR_CampaignFaction faction)
	{
		ResourceName source;
		string role;
		array<int> connectedPlayers = {};
		if (!Replication.IsServer() || !player || !GetGame().GetPlayerManager()) return false;
		GetGame().GetPlayerManager().GetPlayers(connectedPlayers);
		if (!connectedPlayers.Contains(player.GetPlayerId())) return false;
		return !m_bGraphRebuildNeeded && ResolveLoadoutContext(player, slotId, 0, slot, faction, source, role) &&
			(!slot.GetGroup() || slot.GetGroup().GetFaction() == faction);
	}

	bool PreflightVehiclePreset(AICF_GroupSlot slot, SCR_CampaignFaction faction, AICF_VehiclePreset preset, out string reason)
	{
		AICF_VehiclePreset current = AICF_VehiclePreset.Decode(slot.GetVehiclePresetData());
		if (current && current.SameAssignment(preset)) { reason = "ALREADY_APPLIED"; return true; }
		if (!m_VehicleCoordinator || !m_VehicleCoordinator.CanConfigureVehiclePreset(slot, faction, reason)) return false;
		return m_EconomySystem && m_EconomySystem.CanAffordVehiclePreset(faction, preset.m_sPrefab, reason);
	}

	AICF_EconomySystem VehiclePresetEconomy() { return m_EconomySystem; }
	AICF_VehicleCrewReturn VehicleCrewReturn() { return m_VehicleCrewReturn; }
	bool CanResizeVehicleCrew(AICF_GroupSlot slot)
	{
		return m_VehicleCoordinator && !m_VehicleCoordinator.IsControllingMovement(slot) &&
			!m_VehicleCoordinator.IsRestorePending(slot) && !m_VehicleCoordinator.IsInfantryOrderSuspended(slot);
	}
	string VehiclePresetStatus(AICF_GroupSlot slot)
	{
		if (!m_VehicleCoordinator) return "MATCH_UNAVAILABLE";
		return m_VehicleCoordinator.VehiclePresetStatus(slot);
	}

	void RequestVehiclePreset(SCR_PlayerController player, int token, int slot, int revision, int generation, int libraryRevision, int operation, string payload)
	{
		if (!Replication.IsServer() || !player) return;
		if (m_bStopped) { player.AICF_VehiclePresetResult(token, false, "MATCH_UNAVAILABLE", ""); return; }
		if (!m_VehiclePresets) m_VehiclePresets = new AICF_VehiclePresetService(this);
		m_VehiclePresets.Request(player, token, slot, revision, generation, libraryRevision, operation, payload);
	}

	bool ResolveLoadoutContext(SCR_PlayerController player, int slotId, int member, out AICF_GroupSlot slot,
		out SCR_CampaignFaction faction, out ResourceName source, out string role, string targetFaction = "", bool dormant = false)
	{
		if (!Replication.IsServer() || m_bStopped || !m_bRosterReady || !m_Campaign || !m_Campaign.IsMaster() ||
			!m_Campaign.IsRunning() || !player || player.GetPlayerId() <= 0 ||
			GetGame().GetPlayerManager().GetPlayerController(player.GetPlayerId()) != player ||
			slotId < 0 || slotId >= AICF_Stage1Config.GROUP_SLOTS_PER_FACTION || member < 0 || member >= AICF_Stage1Config.MAX_GROUP_SIZE)
			return false;
		faction = SCR_CampaignFaction.Cast(SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()));
		if (!faction || (faction != m_USFaction && faction != m_USSRFaction)) return false;
		string ownKey = m_ContentProfile.GetStableFactionKey(faction.GetFactionKey());
		if (!targetFaction.IsEmpty() && targetFaction != ownKey)
		{
			if ((targetFaction != "US" && targetFaction != "USSR") || !SCR_Global.IsAdmin(player.GetPlayerId())) return false;
			if (targetFaction == "US") faction = m_USFaction;
			else faction = m_USSRFaction;
		}
		if (faction == m_USFaction)
			slot = m_USState.GetSlot(slotId);
		else if (faction == m_USSRFaction)
			slot = m_USSRState.GetSlot(slotId);
		if (!faction || !slot || (!dormant && member >= slot.GetDesiredSize()))
			return false;
		int sourceIndex = member;
		if (slot.HasRosterMember(member)) sourceIndex = slot.GetEquipmentSourceIndex(member);
		source = m_GroupSpawner.ResolveRecruitPrefab(faction, sourceIndex, role);
		return !source.IsEmpty();
	}

	void RequestLoadout(SCR_PlayerController player, int token, int slot, int member, int revision, int operation, string payload,
		string targetFaction = "", int libraryRevision = -1)
	{
		if (!Replication.IsServer() || !player)
			return;
		if (m_bStopped)
		{
			player.AICF_LoadoutResult(token, false, "MATCH_OR_FACTION_UNAVAILABLE");
			return;
		}
		if (slot == AICF_PersonalLoadout.SLOT)
		{
			AICF_PersonalLoadout.Request(player, token, revision, operation, payload, libraryRevision);
			return;
		}
		if (!m_Loadouts)
			m_Loadouts = new AICF_LoadoutService(this);
		m_Loadouts.Request(player, token, slot, member, revision, operation, payload, targetFaction, libraryRevision);
	}
}
