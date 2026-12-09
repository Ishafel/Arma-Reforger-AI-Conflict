class AICAI_ConflictSlot : AICAI_ScenarioGroupAuthority
{
	AICF_MatchController Controller;
	AICF_FactionState FactionState;
	SCR_CampaignFaction CampaignFaction;
	AICF_GroupSlot Slot;
	SCR_AIGroup Group;
	int Epoch, Generation, Order, LastProbe, LastRouteReport, LastLocalSearch, RevisionFence, Retargets, AssignmentRevision;
	int FormationId;
	int AICAI_FootAuditAt, AICAI_FootRouteAuditAt;
	bool AICAI_FootAuditActive;
	string AICAI_FootAuditTrip;
	string TransportTrip;
	float Deadline;
	bool Ready, Returned, Claiming, NativeSuppressed, Arrived;
	ChimeraCharacter Leader;
	SCR_CampaignMilitaryBaseComponent Objective;
	vector Destination;
	ref AICAI_ScenarioGroupLocomotion Permit;
	ref AICAI_ConflictFormationBinding Formation;
	ref array<vector> Points;
	ref array<ref array<vector>> FormationPaths = {};

	int ActiveTask()
	{
		if (Formation)
			return FormationId;
		return Order;
	}

	override bool IsCurrent(SCR_AIGroup group, int matchEpoch, int generation)
	{
		if (!Replication.IsServer() || group != Group || matchEpoch != Epoch || generation != Generation || Returned)
			return false;
		return Controller && AICF_MatchController.GetActiveController() == Controller && Controller.IsAIQuotaSlotCurrent(FactionState, Slot)
			&& Slot.GetGroup() == Group && Slot.GetSpawnGeneration() == Generation && Slot.IsCombatReady();
	}
}

class AICAI_ConflictRuntime : AICAI_ConflictFormationLookup
{
	int GetMatchEpoch()
	{
		return m_Epoch;
	}

	protected static const ResourceName US_NATIVE = "{E45F1E163F5CA080}Prefabs/Characters/Factions/BLUFOR/US_Army/Character_US_SL.et";
	protected static const ResourceName USSR_NATIVE = "{5436629450D8387A}Prefabs/Characters/Factions/OPFOR/USSR_Army/Character_USSR_SL.et";
	protected static const ResourceName US_OWNED = "{D4EB7E38075156E1}Prefabs/AIConflictAICAI/AICAI_LeaderUS.et";
	protected static const ResourceName USSR_OWNED = "{F42262BC1FD55F4E}Prefabs/AIConflictAICAI/AICAI_LeaderUSSR.et";
	protected ref map<EntityID, ref AICAI_ConflictSlot> m_Selected = new map<EntityID, ref AICAI_ConflictSlot>();
	protected ref AICAI_OrderController m_Orders;
	protected ref AICAI_ConflictFormationProvider m_FormationProvider;
	protected string m_FormationPublisher;
	protected int m_FormationAccessAt, m_FormationProbeRouteAt, m_FormationProbeFirstPlayerAt;
	protected bool m_FormationProbeStaged, m_FormationProbeRouteRequested;
	protected bool m_AICAI_FootAudit;
	protected AICF_MatchController m_Controller;
	protected AICF_OrderPlanner m_Planner;
	protected int m_Epoch;

	void AICAI_ConflictRuntime(AICF_MatchController controller, AICF_OrderPlanner planner)
	{
		m_Controller = controller;
		m_Planner = planner;
		m_Epoch = Math.Max(1, System.GetTickCount());
		m_Orders = new AICAI_OrderController();
		string footAudit;
		m_AICAI_FootAudit = System.GetCLIParam("aicfOwnFootHandoffAudit", footAudit) && footAudit == "on";
		string rosterAudit;
		if (System.GetCLIParam("aicfOwnFormationRosterAudit", rosterAudit) && rosterAudit == "on")
			AICAI_ConflictFormationRoster.AuditStockPrefabs();
		string formationSide;
		if (System.GetCLIParam("aicfOwnFormationSide", formationSide) && (formationSide == "US" || formationSide == "USSR"))
		{
			m_FormationProvider = new AICAI_ConflictFormationProvider(this);
			System.GetCLIParam("aicfOwnFormationPublisher", m_FormationPublisher);
		}
		GetGame().GetCallqueue().CallLater(Update, 75, true);
	}

	static bool Select(AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		if (!Replication.IsServer() || !slot || !faction || slot.GetSlotId() != 0)
			return false;
		string variant, enabled;
		return System.GetCLIParam("aicfScenarioVariant", variant) && variant == "Stock"
			&& System.GetCLIParam("aicfOwnBots", enabled) && enabled == "on";
	}

	bool Add(AICF_FactionState state, SCR_CampaignFaction faction, AICF_GroupSlot slot, SCR_AIGroup group)
	{
		if (!slot || !faction || !group || !group.m_aUnitPrefabSlots || group.GetAgentsCount() != 0)
			return false;
		int seeded = slot.AICAI_GetInitialOwnRosterSize();
		ResourceName selected;
		if (seeded > 0)
		{
			if (!AICAI_ConflictInitialRoster.ReplaceBeforeSpawn(slot, faction, group, selected))
				return false;
		}
		else
		{
			ResourceName expected = US_NATIVE;
			selected = US_OWNED;
			if (faction.GetFactionKey() == "USSR")
			{
				expected = USSR_NATIVE;
				selected = USSR_OWNED;
			}
			if (group.m_aUnitPrefabSlots.Count() != 1 || group.m_aUnitPrefabSlots[0] != expected)
				return false;
			Resource prefab = Resource.Load(selected);
			if (!prefab || !prefab.IsValid())
				return false;
			group.m_aUnitPrefabSlots[0] = selected;
		}
		string formationSide;
		int desiredSize = 1;
		if (System.GetCLIParam("aicfOwnFormationSide", formationSide) && formationSide == faction.GetFactionKey())
			desiredSize = 2;
		if (seeded > 0)
			desiredSize = seeded;
		slot.SetDesiredSize(desiredSize);
		AICAI_ConflictSlot entry = new AICAI_ConflictSlot();
		entry.Controller = m_Controller;
		entry.FactionState = state;
		entry.CampaignFaction = faction;
		entry.Slot = slot;
		entry.Group = group;
		entry.Epoch = m_Epoch;
		entry.Generation = slot.GetSpawnGeneration();
		m_Selected.Set(group.GetID(), entry);
		PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 group=%5 phase=registered prefab=%6",
			m_Epoch, faction.GetFactionKey(), slot.GetSlotId(), entry.Generation, group.GetID(), selected);
		return true;
	}

	void Ready(AICF_GroupSlot slot)
	{
		if (!slot || !slot.GetGroup())
			return;
		AICAI_ConflictSlot entry = m_Selected.Get(slot.GetGroup().GetID());
		if (entry && entry.Slot == slot && entry.IsCurrent(entry.Group, m_Epoch, entry.Generation))
		{
			entry.Ready = true;
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 group=%5 phase=deploymentReady",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), slot.GetSlotId(), entry.Generation, entry.Group.GetID());
		}
	}

	void Update()
	{
		if (AICF_MatchController.GetActiveController() != m_Controller)
			return;
		if (m_FormationProvider)
			m_FormationProvider.Start(m_Controller);
		m_Orders.Update();
		array<EntityID> retired = {};
		foreach (EntityID groupId, AICAI_ConflictSlot entry : m_Selected)
		{
			entry.AICAI_FootAuditActive = false;
			if (m_AICAI_FootAudit)
				AICAI_AuditFootScope(entry, groupId);
			if (!entry.Ready)
				continue;
			if (!entry.IsCurrent(entry.Group, m_Epoch, entry.Generation))
			{
				retired.Insert(groupId);
				continue;
			}
			if (entry.Formation)
				ReadFormationMove(entry);
			else if (!entry.Order && !entry.Permit)
				TryAcquire(entry);
			else if (entry.Order)
				ReadMove(entry);
			if (entry.Returned)
				retired.Insert(groupId);
		}
		foreach (EntityID groupId : retired)
			Retire(groupId);
		if (m_FormationProvider)
		{
			UpdateFormationAccess();
			m_FormationProvider.Update();
		}
	}

	protected void UpdateFormationAccess()
	{
		string probeCase, testPlayer;
		bool diagnostic = !m_FormationProbeStaged && RplSession.Mode() == RplMode.Dedicated
			&& System.GetCLIParam("aicaiConflictFormationProbe", probeCase) && AICAI_ConflictFormationClientProbe.CaseMatches(probeCase)
			&& System.GetCLIParam("aicfOwnFormationProbePlayer", testPlayer) && testPlayer.ToInt() > 0;
		if ((m_FormationPublisher == "" && !diagnostic) || (m_FormationAccessAt && System.GetTickCount(m_FormationAccessAt) < 300))
			return;
		m_FormationAccessAt = System.GetTickCount();
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players)
			return;
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (EntityID groupId, AICAI_ConflictSlot entry : m_Selected)
		{
			bool hasFormation = entry.Slot.GetDesiredSize() == 2 && entry.Formation && entry.Formation.IsCurrent();
			foreach (int id : ids)
			{
				SCR_PlayerController player = SCR_PlayerController.Cast(players.GetPlayerController(id));
				if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player))
					continue;
				if (diagnostic && ids.Count() == 1 && id == testPlayer.ToInt())
				{
				if (!m_FormationProbeFirstPlayerAt)
					m_FormationProbeFirstPlayerAt = System.GetTickCount();
					if (hasFormation)
						TryStageFormationProbe(entry, player, probeCase);
				else if (probeCase != "authorized" && System.GetTickCount(m_FormationProbeFirstPlayerAt) >= 12000
					&& AICAI_ConflictFormationRoster.Selected(entry.Slot, entry.CampaignFaction) && entry.Slot.IsCombatReady()
					&& entry.Slot.GetWaypoint() && entry.Slot.GetWaypoint() == entry.Group.GetCurrentWaypoint())
					TryStageFormationProbe(entry, player, probeCase);
					else
						TryStageFormationProbeRoute(entry, player);
					continue;
				}
				if (hasFormation && m_FormationPublisher != "" && GetGame().GetBackendApi()
					&& GetGame().GetBackendApi().GetPlayerIdentityId(id) == m_FormationPublisher)
					GrantFormation(player, entry.CampaignFaction, entry.Slot.GetSlotId());
			}
		}
	}

	protected void TryStageFormationProbeRoute(AICAI_ConflictSlot entry, SCR_PlayerController player)
	{
		string enabled;
		if (m_FormationProbeRouteRequested || !System.GetCLIParam("aicfOwnFormationProbeRoute", enabled) || enabled != "on"
			|| entry.ActiveTask() || entry.Slot.HasPendingOrderRecovery() || entry.Slot.HasPlayerStrategicIntent())
			return;
		array<ChimeraCharacter> members = {};
		if (!AICAI_ConflictFormationRoster.Collect(entry.Slot, entry.CampaignFaction, members))
			return;
		SCR_PlayerFactionAffiliationComponent affiliation = SCR_PlayerFactionAffiliationComponent.Cast(player.FindComponent(SCR_PlayerFactionAffiliationComponent));
		if (!affiliation)
			return;
		if (SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()) != entry.CampaignFaction)
		{
			affiliation.SetFaction_S(entry.CampaignFaction);
			return;
		}
		string waitForMap;
		if (System.GetCLIParam("aicfOwnFormationProbeWaitForMap", waitForMap) && waitForMap == "on"
			&& !player.AICAI_ConflictFormationMapProbeReady())
			return;
		if (m_FormationProbeRouteAt && System.GetTickCount(m_FormationProbeRouteAt) < 2000)
			return;
		m_FormationProbeRouteAt = System.GetTickCount();
		array<float> ranges = {22, 16, 12, 28};
		foreach (float range : ranges)
		{
			for (int bearing = 0; bearing < 16; bearing++)
			{
				float angle = bearing * 22.5 * Math.DEG2RAD;
				vector direction = Vector(Math.Cos(angle), 0, Math.Sin(angle));
				vector position = members[0].GetOrigin() + direction * range;
				position[1] = members[0].GetWorld().GetSurfaceY(position[0], position[2]);
				if (!ProbeShapeReachable(members, position, direction, AICAI_FormationShape.Column)
					|| !ProbeShapeReachable(members, position, direction, AICAI_FormationShape.Line))
					continue;
				string reason;
				vector resolved;
				bool deferred;
				m_FormationProbeRouteRequested = true;
				bool accepted = m_Controller.RequestPlayerPointOrder(player, player.GetPlayerId(), entry.Slot.GetSlotId(), position, reason, resolved, deferred);
				PrintFormat("AICAI_CONFLICT_FORMATION_PROBE side=server stage=pointRequest player=%1 accepted=%2 deferred=%3 reason=%4 target=%5 range=%6",
					player.GetPlayerId(), accepted, deferred, reason, position, range);
				return;
			}
		}
		PrintFormat("AICAI_CONFLICT_FORMATION_PROBE side=server stage=noReachableShapePair faction=%1 leader=%2 wing=%3",
			entry.CampaignFaction.GetFactionKey(), members[0].GetOrigin(), members[1].GetOrigin());
	}

	protected bool ProbeShapeReachable(array<ChimeraCharacter> actors, vector anchor, vector direction, AICAI_FormationShape shape)
	{
		foreach (int index, ChimeraCharacter actor : actors)
		{
			AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
			vector target, hit;
			if (!agent || !agent.GetMovementComponent() || !agent.GetMovementComponent().GetPathfindingComponent()
				|| !AICAI_FormationLayout.TryTarget(shape, index, anchor, direction, 4, target))
				return false;
			target[1] = actor.GetWorld().GetSurfaceY(target[0], target[2]);
			array<vector> route = {target};
			AICAI_FootRoute clearance = new AICAI_FootRoute();
			AICAI_MovementRequest request = new AICAI_MovementRequest(target, 1.5, AICAI_MovementSpeed.Normal, 1000, true);
			if (!agent.GetMovementComponent().GetPathfindingComponent().RayTrace(actor.GetOrigin(), target, hit)
				|| !clearance.Accept(actor, request, route))
				return false;
		}
		return true;
	}

	protected void TryStageFormationProbe(AICAI_ConflictSlot entry, SCR_PlayerController player, string probeCase)
	{
		SCR_CampaignFaction targetFaction = entry.CampaignFaction;
		if (probeCase == "wrong-faction")
			targetFaction = m_Controller.AICAI_OtherFaction(targetFaction);
		SCR_PlayerFactionAffiliationComponent affiliation = SCR_PlayerFactionAffiliationComponent.Cast(player.FindComponent(SCR_PlayerFactionAffiliationComponent));
		if (!targetFaction || !affiliation)
			return;
		if (SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()) != targetFaction)
		{
			affiliation.SetFaction_S(targetFaction);
			return;
		}
		if (probeCase == "authorized" && !GrantFormation(player, entry.CampaignFaction, entry.Slot.GetSlotId()))
			return;
		m_FormationProbeStaged = AICAI_ConflictFormationClientProbe.Stage(player, entry.Slot, m_Epoch, 12042);
	}

	override AICAI_ConflictFormationContext LookupFormation(SCR_CampaignFaction faction, int slot)
	{
		foreach (EntityID groupId, AICAI_ConflictSlot entry : m_Selected)
		{
			if (entry.CampaignFaction != faction || entry.Slot.GetSlotId() != slot || entry.Slot.GetDesiredSize() != 2 || !entry.Formation || entry.FormationId <= 0
				|| !entry.IsCurrent(entry.Group, m_Epoch, entry.Generation) || entry.AssignmentRevision != entry.Slot.GetStrategicAssignmentRevision())
				continue;
			AICAI_ConflictFormationContext context = new AICAI_ConflictFormationContext();
			context.Binding = entry.Formation;
			context.Slot = entry.Slot;
			context.CampaignFaction = faction;
			context.Epoch = m_Epoch;
			context.Generation = entry.Generation;
			context.AssignmentRevision = entry.AssignmentRevision;
			context.FormationId = entry.FormationId;
			return context;
		}
		return null;
	}

	bool GrantFormation(SCR_PlayerController player, SCR_CampaignFaction faction, int slot)
	{
		return m_FormationProvider && m_FormationProvider.Grant(player, faction, slot);
	}

	bool HasLiveAssignment(AICF_GroupSlot slot)
	{
		if (!slot || !slot.GetGroup())
			return false;
		AICAI_ConflictSlot entry = m_Selected.Get(slot.GetGroup().GetID());
		if (!entry || entry.Slot != slot || entry.AssignmentRevision != slot.GetStrategicAssignmentRevision()
			|| !entry.IsCurrent(entry.Group, m_Epoch, entry.Generation) || !entry.Leader
			|| entry.Leader.GetWorld().GetWorldTime() >= entry.Deadline)
			return false;
		if (entry.Formation && entry.Formation.IsCurrent())
		{
			AICAI_FormationSnapshot formation = entry.Formation.GetFormation().Read(entry.FormationId);
			return formation && formation.GetStatus() <= AICAI_FormationStatus.Succeeded;
		}
		if (!entry.Order || !entry.Permit || !entry.Permit.Allows(entry.Leader, AICAI_MovementAdapter.FindAgent(entry.Leader)))
			return false;
		AICAI_OrderSnapshot move;
		return m_Orders.Read(m_Orders.ScenarioIssuer(), entry.Order, move) == AICAI_OrderRequestResult.Accepted
			&& move && move.GetStatus() <= AICAI_OrderStatus.Succeeded;
	}

	bool OwnsWaypoint(AICF_GroupSlot slot)
	{
		if (!slot || !slot.GetGroup())
			return false;
		AICAI_ConflictSlot entry = m_Selected.Get(slot.GetGroup().GetID());
		if (!entry || entry.Slot != slot || (!entry.Claiming && !entry.Permit && !entry.Formation)
			|| !entry.IsCurrent(entry.Group, m_Epoch, entry.Generation))
			return false;
		if (!entry.NativeSuppressed)
		{
			entry.NativeSuppressed = true;
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 phase=nativeWaypointDeferred order=%5 revision=%6",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), slot.GetSlotId(), entry.Generation, entry.Order, entry.AssignmentRevision);
		}
		return true;
	}

	protected void TryAcquire(AICAI_ConflictSlot entry)
	{
		if (entry.Slot.HasPendingOrderRecovery() || entry.Slot.IsLoneSurvivorRetreat() || entry.Slot.IsTemporaryRouteReplanHold()
			|| entry.Slot.IsPersistentStuckFieldHold())
		{
			if (entry.AICAI_FootAuditActive)
				PrintFormat("%1 stage=gate reason=SLOT_WALK_CONTROL_HOLD", AICAI_FootAuditPrefix(entry));
			return;
		}
		if (entry.RevisionFence && m_Controller.AICAI_GraphRevision() <= entry.RevisionFence)
		{
			if (entry.AICAI_FootAuditActive)
				PrintFormat("%1 stage=gate reason=REVISION_FENCE fence=%2", AICAI_FootAuditPrefix(entry), entry.RevisionFence);
			return;
		}
		if (entry.LastProbe && System.GetTickCount(entry.LastProbe) < 500)
			return;
		entry.LastProbe = System.GetTickCount();
		if (m_AICAI_FootAudit && !entry.AICAI_FootAuditTrip.IsEmpty())
		{
			entry.AICAI_FootAuditActive = !entry.AICAI_FootRouteAuditAt || System.GetTickCount(entry.AICAI_FootRouteAuditAt) >= 2500;
			if (entry.AICAI_FootAuditActive)
				entry.AICAI_FootRouteAuditAt = entry.LastProbe;
		}
		if (m_FormationProvider && (entry.Slot.GetDesiredSize() == 2 || !entry.Slot.AICAI_CompletedRoadTrip().IsEmpty()))
		{
			TryAcquireFormation(entry);
			return;
		}
		if (entry.Slot.GetDesiredSize() != 1)
			return;
		ChimeraCharacter actor = ChimeraCharacter.Cast(entry.Slot.GetRosterMember(0));
		AIWaypoint waypoint = entry.Slot.GetWaypoint();
		if (!actor || !actor.FindComponent(AICAI_LocomotionComponent) || entry.Group.GetAgentsCount() != 1 || !waypoint)
			return;
		SCR_CharacterControllerComponent character = SCR_CharacterControllerComponent.Cast(actor.GetCharacterController());
		if (!character || character.IsLoitering() || character.GetScrInputContext().m_iLoiteringType >= 0 || actor.IsInVehicle())
			return;
		AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
		AIBaseMovementComponent movement;
		if (agent)
			movement = agent.GetMovementComponent();
		if (!movement || entry.Group.GetCurrentWaypoint() != waypoint || !entry.Slot.GetTargetBase())
			return;
		vector start = actor.GetOrigin();
		vector target = waypoint.GetOrigin();
		float distance = vector.DistanceXZ(start, target);
		if (distance < 8)
			return;
		array<AIWaypoint> waypoints = {};
		entry.Group.GetWaypoints(waypoints);
		if (waypoints.Count() != 1 || waypoints[0] != waypoint)
			return;
		array<vector> raw = {};
		movement.GetCurrentPath(raw);
		bool nativePath = raw.Count() >= 2 && CapturePath(entry, start, target, raw);
		if (!nativePath)
		{
			if (distance > 60)
				return;
			entry.Destination = target;
			entry.Points = {target};
		}
		AICAI_MovementRequest request = new AICAI_MovementRequest(entry.Destination, 3, AICAI_MovementSpeed.Normal, 120000, true);
		AICAI_FootRoute clearance = new AICAI_FootRoute();
		bool acceptedPath = clearance.Accept(actor, request, entry.Points);
		bool localPath;
		if (!acceptedPath && (!entry.LastLocalSearch || System.GetTickCount(entry.LastLocalSearch) >= 2500))
		{
			entry.LastLocalSearch = System.GetTickCount();
			localPath = AICAI_ConflictFootRoute.Build(actor, movement.GetPathfindingComponent(), target, entry.Points);
			if (localPath)
			{
				entry.Destination = target;
				request = new AICAI_MovementRequest(target, 3, AICAI_MovementSpeed.Normal, 120000, true);
				acceptedPath = clearance.Accept(actor, request, entry.Points);
			}
		}
		if (!entry.LastRouteReport || System.GetTickCount(entry.LastRouteReport) >= 5000)
		{
			entry.LastRouteReport = System.GetTickCount();
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 phase=routeCandidate metres=%4 native=%5 points=%6 checked=%7 start=%8 target=%9",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), distance, nativePath, entry.Points.Count(), acceptedPath, start, target);
		}
		if (!acceptedPath)
			return;
		if (localPath)
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 phase=localFootRoute points=%4 metres=%5", m_Epoch,
				entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Points.Count(), distance);
		entry.Objective = entry.Slot.GetTargetBase();
		entry.Leader = actor;
		entry.AssignmentRevision = entry.Slot.GetStrategicAssignmentRevision();
		entry.Claiming = true;
		m_Planner.SuspendOrderForVehicle(entry.Slot);
		array<ChimeraCharacter> roster = {actor};
		AICAI_ScenarioGroupLocomotion permit = AICAI_ScenarioGroupLocomotion.Register(entry.Group, m_Epoch, entry.Generation, roster, entry);
		entry.Claiming = false;
		if (!permit || m_Orders.Attach(actor, permit) != AICAI_OrderRequestResult.Accepted)
		{
			if (permit)
				AICAI_ScenarioGroupLocomotion.Release(entry.Group, m_Epoch, entry.Generation, permit);
			ReturnToMode(entry, "AICAI_HANDOFF_REFUSED");
			return;
		}
		entry.Permit = permit;
		entry.Deadline = actor.GetWorld().GetWorldTime() + 120000;
		AICAI_OrderSnapshot snapshot;
		if (m_Orders.IssueGenerated(m_Orders.ScenarioIssuer(), actor, request, entry.Deadline,
			entry.Order, snapshot) != AICAI_OrderRequestResult.Accepted)
		{
			ReturnToMode(entry, "AICAI_ORDER_REFUSED");
			return;
		}
		PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 group=%5 phase=ownMove order=%6 base=%7 at=%8 target=%9",
			m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, entry.Group.GetID().ToString(), entry.Order,
			entry.Objective.GetCallsign(), actor.GetOrigin(), entry.Destination);
		PrintFormat("AICAI_CONFLICT match=%1 slot=%2 order=%3 assignment=%4 deadline=%5", m_Epoch, entry.Slot.GetSlotId(),
			entry.Order, entry.AssignmentRevision, entry.Deadline);
	}

	protected string AICAI_FootAuditPrefix(AICAI_ConflictSlot entry)
	{
		EntityID groupId = EntityID.INVALID;
		if (entry.Group)
			groupId = entry.Group.GetID();
		return string.Format("AICAI_CONFLICT_FOOT_AUDIT trip=%1 group=%2 revision=%3",
			entry.AICAI_FootAuditTrip, groupId, entry.Slot.GetStrategicAssignmentRevision());
	}

	protected void AICAI_AuditFootScope(AICAI_ConflictSlot entry, EntityID groupId)
	{
		if (!entry.Slot)
			return;
		int stoppedGeneration, completedRevision;
		string stoppedTrip;
		entry.Slot.AICAI_ReadFootHandoffAudit(stoppedTrip, stoppedGeneration, completedRevision);
		entry.AICAI_FootAuditTrip = stoppedTrip;
		if (entry.AICAI_FootAuditTrip.IsEmpty() || (entry.AICAI_FootAuditAt && System.GetTickCount(entry.AICAI_FootAuditAt) < 2500))
			return;
		entry.AICAI_FootAuditAt = System.GetTickCount();
		entry.AICAI_FootAuditActive = true;
		PrintFormat("AICAI_CONFLICT_FOOT_AUDIT trip=%1 group=%2 revision=%3 stage=scope generation=%4 stoppedGeneration=%5 completedRevision=%6 transportControls=%7 current=%8 provider=%9",
			entry.AICAI_FootAuditTrip, groupId, entry.Slot.GetStrategicAssignmentRevision(), entry.Slot.GetSpawnGeneration(), stoppedGeneration, completedRevision,
			m_Controller.AICAI_TransportControlsSlot(entry.Slot), entry.Ready && entry.IsCurrent(entry.Group, m_Epoch, entry.Generation), m_FormationProvider != null);
		if (!completedRevision)
			PrintFormat("%1 stage=gate reason=HANDOFF_NOT_COMMITTED", AICAI_FootAuditPrefix(entry));
		else if (entry.Slot.AICAI_CompletedRoadTrip().IsEmpty())
			PrintFormat("%1 stage=gate reason=COMPLETED_TRIP_STALE", AICAI_FootAuditPrefix(entry));
	}

	protected void AICAI_AuditFootCollect(AICAI_ConflictSlot entry, bool collected)
	{
		RplComponent groupRpl = RplComponent.Cast(entry.Group.FindComponent(RplComponent));
		string prefix = AICAI_FootAuditPrefix(entry);
		PrintFormat("%1 stage=collect accepted=%2 desired=%3 agents=%4 groupMaster=%5 players=%6 recruiting=%7 combatReady=%8 selected=%9",
			prefix, collected, entry.Slot.GetDesiredSize(), entry.Group.GetAgentsCount(), groupRpl && groupRpl.IsMaster(),
			entry.Group.GetPlayerCount(), entry.Slot.IsRecruitingInfantry(), entry.Slot.IsCombatReady(),
			AICAI_ConflictFormationRoster.Selected(entry.Slot, entry.CampaignFaction));
		if (collected)
			return;
		for (int position; position < entry.Slot.GetDesiredSize() && position < 3; position++)
		{
			ChimeraCharacter actor = ChimeraCharacter.Cast(entry.Slot.GetRosterMember(position));
			if (!actor)
			{
				PrintFormat("%1 stage=collectMember position=%2 reason=ACTOR_MISSING", prefix, position);
				continue;
			}
			AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
			PrintFormat("%1 stage=collectMember position=%2 actor=%3 authority=%4 groupMatch=%5 inVehicle=%6 factionMatch=%7 prefab=%8 locomotion=%9",
				prefix, position, actor.GetID(), AICAI_MovementAdapter.HasAuthority(actor), agent && agent.GetParentGroup() == entry.Group,
				actor.IsInVehicle(), SCR_Faction.GetEntityFaction(actor) == entry.CampaignFaction, SCR_ResourceNameUtils.GetPrefabName(actor),
				actor.FindComponent(AICAI_LocomotionComponent) != null);
		}
	}

	protected void AICAI_AuditFootRoute(AICAI_ConflictSlot entry, int position, ChimeraCharacter actor, array<vector> nativePoints,
		vector target, int points, string evidence)
	{
		float nativeTargetGap = -1;
		if (!nativePoints.IsEmpty())
			nativeTargetGap = Math.Min(vector.DistanceXZ(nativePoints[0], target), vector.DistanceXZ(nativePoints[nativePoints.Count() - 1], target));
		PrintFormat("%1 stage=route position=%2 actor=%3 from=%4 to=%5 nativePoints=%6 nativeTargetGap=%7 resultPoints=%8 reason=%9",
			AICAI_FootAuditPrefix(entry), position, actor.GetID(), actor.GetOrigin(), target, nativePoints.Count(), nativeTargetGap, points, evidence);
	}

	protected void TryAcquireFormation(AICAI_ConflictSlot entry)
	{
		string probeRoute;
		if (RplSession.Mode() == RplMode.Dedicated && System.GetCLIParam("aicfOwnFormationProbeRoute", probeRoute) && probeRoute == "on"
			&& (!m_FormationProbeRouteRequested || entry.Slot.GetTargetKind() != AICF_EOrderTargetKind.POSITION))
		{
			if (entry.AICAI_FootAuditActive)
				PrintFormat("%1 stage=gate reason=POSITION_PROBE_ONLY", AICAI_FootAuditPrefix(entry));
			return;
		}
		array<ChimeraCharacter> members = {};
		bool collected = AICAI_ConflictFormationRoster.Collect(entry.Slot, entry.CampaignFaction, members);
		if (entry.AICAI_FootAuditActive)
			AICAI_AuditFootCollect(entry, collected);
		if (!collected)
			return;
		AIWaypoint waypoint = entry.Slot.GetWaypoint();
		SCR_CampaignMilitaryBaseComponent objective = entry.Slot.GetTargetBase();
		AIWaypoint current = entry.Group.GetCurrentWaypoint();
		bool hasTarget = objective != null || entry.Slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION;
		array<AIWaypoint> queued = {};
		if ((!waypoint || !hasTarget || current != waypoint) && !entry.AICAI_FootAuditActive)
			return;
		entry.Group.GetWaypoints(queued);
		bool exactWaypoint = waypoint && current == waypoint && queued.Count() == 1 && queued[0] == waypoint;
		if (entry.AICAI_FootAuditActive)
			PrintFormat("%1 stage=waypoint expected=%2 current=%3 count=%4 exact=%5 targetValid=%6", AICAI_FootAuditPrefix(entry), waypoint, current, queued.Count(), exactWaypoint, hasTarget);
		if (!exactWaypoint || !hasTarget)
			return;
		vector anchor = waypoint.GetOrigin();
		vector direction = anchor - members[0].GetOrigin();
		if (vector.DistanceXZ(anchor, members[0].GetOrigin()) < 8)
		{
			if (entry.AICAI_FootAuditActive)
				PrintFormat("%1 stage=gate reason=LEADER_ALREADY_NEAR_WAYPOINT", AICAI_FootAuditPrefix(entry));
			return;
		}
		direction[1] = 0;
		direction.Normalize();
		entry.FormationPaths.Clear();
		bool allPaths = true;
		foreach (int position, ChimeraCharacter actor : members)
		{
			vector target;
			if (!AICAI_FormationLayout.TryTarget(AICAI_FormationShape.Column, position, anchor, direction, 4, target))
			{
				if (entry.AICAI_FootAuditActive)
					PrintFormat("%1 stage=route position=%2 actor=%3 reason=INVALID_COLUMN_OFFSET", AICAI_FootAuditPrefix(entry), position, actor.GetID());
				return;
			}
			target[1] = actor.GetWorld().GetSurfaceY(target[0], target[2]);
			array<vector> nativePoints = {};
			AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
			if (agent && agent.GetMovementComponent())
				agent.GetMovementComponent().GetCurrentPath(nativePoints);
			array<vector> path = {};
			string routeEvidence;
			bool prepared = PrepareFormationRouteEvidence(actor, nativePoints, target, path, routeEvidence);
			if (entry.AICAI_FootAuditActive)
				AICAI_AuditFootRoute(entry, position, actor, nativePoints, target, path.Count(), routeEvidence);
			if (!prepared && !entry.AICAI_FootAuditActive)
				return;
			allPaths = allPaths && prepared;
			entry.FormationPaths.Insert(path);
		}
		if (!allPaths)
			return;
		entry.Leader = members[0];
		entry.Objective = objective;
		entry.TransportTrip = entry.Slot.AICAI_CompletedRoadTrip();
		entry.AssignmentRevision = entry.Slot.GetStrategicAssignmentRevision();
		entry.Claiming = true;
		m_Planner.SuspendOrderForVehicle(entry.Slot);
		entry.Formation = AICAI_ConflictFormationBinding.Open(entry.Slot, entry.CampaignFaction, m_Epoch, entry, m_Orders);
		entry.Claiming = false;
		if (!entry.Formation || !entry.Formation.GetFormation().Issue(entry.Formation.GetCommander(), entry.AssignmentRevision,
			AICAI_FormationCommand.Follow, anchor, direction, AICAI_FormationShape.Column, AICAI_MovementSpeed.Normal, 120000, entry.FormationId))
		{
			if (entry.AICAI_FootAuditActive)
				PrintFormat("%1 stage=gate reason=OWNED_FORMATION_REFUSED", AICAI_FootAuditPrefix(entry));
			ReturnToMode(entry, "AICAI_FORMATION_REFUSED");
			return;
		}
		entry.Deadline = entry.Formation.GetFormation().Read(entry.FormationId).GetDeadline();
		PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 phase=formationOwned id=%5 assignment=%6 deadline=%7 group=%8",
			m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, entry.FormationId, entry.AssignmentRevision,
			entry.Deadline, entry.Group.GetID());
		if (!entry.TransportTrip.IsEmpty())
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=footOwned formation=%2 group=%3 members=%4", entry.TransportTrip,
				entry.FormationId, entry.Group.GetID(), members.Count());
	}

	protected bool PrepareFormationRoute(ChimeraCharacter actor, array<vector> previous, vector target, array<vector> points)
	{
		string evidence;
		return PrepareFormationRouteEvidence(actor, previous, target, points, evidence);
	}

	protected bool PrepareFormationRouteEvidence(ChimeraCharacter actor, array<vector> previous, vector target, array<vector> points, out string evidence)
	{
		vector start = actor.GetOrigin();
		points.Clear();
		if (previous && previous.Count() > 1)
		{
			int last = previous.Count() - 1;
			array<vector> oriented = {};
			if (vector.Distance(previous[0], target) < vector.Distance(previous[last], target))
			{
				for (int index = last; index >= 0; index--)
					oriented.Insert(previous[index]);
			}
			else
				oriented.Copy(previous);
			if (vector.DistanceXZ(oriented[last], target) <= 8)
			{
				int first = ClosestSegment(start, oriented) + 1;
				for (int next = first; next <= last; next++)
					points.Insert(oriented[next]);
			}
		}
		if (points.IsEmpty() && vector.DistanceXZ(start, target) > 60)
		{
			evidence = "DISTANCE_LIMIT";
			return false;
		}
		bool usedNative = !points.IsEmpty();
		points.Insert(target);
		AICAI_MovementRequest request = new AICAI_MovementRequest(target, 1.5, AICAI_MovementSpeed.Normal, 1000, true);
		AICAI_FootRoute clearance = new AICAI_FootRoute();
		if (clearance.Accept(actor, request, points))
		{
			evidence = "DIRECT_ACCEPTED";
			if (usedNative)
				evidence = "NATIVE_CORNERS_ACCEPTED";
			return true;
		}
		AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
		if (!agent || !agent.GetMovementComponent())
		{
			evidence = "ACTOR_MOVEMENT_UNAVAILABLE";
			return false;
		}
		if (!AICAI_ConflictFootRoute.Build(actor, agent.GetMovementComponent().GetPathfindingComponent(), target, points, request.GetArrivalRadius()))
		{
			evidence = "LOCAL_SEARCH_FAILED";
			return false;
		}
		bool accepted = clearance.Accept(actor, request, points);
		evidence = "LOCAL_CLEARANCE_REFUSED";
		if (accepted)
			evidence = "LOCAL_ACCEPTED";
		return accepted;
	}

	protected void ReadFormationMove(AICAI_ConflictSlot entry)
	{
		if (!entry.Formation.IsCurrent() || entry.Slot.GetStrategicAssignmentRevision() != entry.AssignmentRevision)
		{
			ReturnToMode(entry, "AICAI_FORMATION_STALE");
			return;
		}
		AICAI_FormationController formation = entry.Formation.GetFormation();
		formation.Update();
		AICAI_FormationSnapshot snapshot = formation.Read(entry.FormationId);
		if (snapshot && snapshot.GetStatus() <= AICAI_FormationStatus.Running)
		{
			for (int slot = 0; slot < snapshot.GetMemberCount(); slot++)
			{
				AICAI_FormationRoute route = formation.ReadRoute(entry.FormationId, slot);
				if (!route)
					continue;
				array<vector> points = {};
				bool sameDeadline = route.GetAttempt().GetDeadline() == entry.Deadline;
				bool prepared = sameDeadline && PrepareFormationRoute(snapshot.GetMember(slot).GetBot(), entry.FormationPaths[slot], route.GetTarget(), points);
				bool delivered = prepared && formation.CompleteRoute(route, points);
				if (!delivered)
					formation.RejectRoute(route);
				PrintFormat("AICAI_CONFLICT match=%1 group=%2 phase=formationRoute formation=%3 member=%4 child=%5 delivered=%6 sameDeadline=%7 prepared=%8 target=%9",
					m_Epoch, entry.Group.GetID(), entry.FormationId, slot, route.GetChildOrder(), delivered, sameDeadline, prepared, route.GetTarget());
			}
			return;
		}
		if (!snapshot || snapshot.GetStatus() != AICAI_FormationStatus.Succeeded)
		{
			ReturnToMode(entry, "AICAI_FORMATION_FAILED");
			return;
		}
		if (!entry.Objective)
		{
			ReturnToMode(entry, "AICAI_POSITION_CONFIRMED");
			return;
		}
		entry.Arrived = true;
		if (BaseResultCurrent(entry))
			ConfirmBase(entry);
		else if (entry.Leader.GetWorld().GetWorldTime() >= entry.Deadline)
			ReturnToMode(entry, "AICAI_BASE_UNCONFIRMED");
	}

	void BaseChanged(SCR_CampaignMilitaryBaseComponent base, Faction newOwner)
	{
		foreach (EntityID groupId, AICAI_ConflictSlot entry : m_Selected)
		{
			if (!entry.ActiveTask() || entry.Objective != base)
				continue;
			if (entry.Arrived && newOwner == entry.CampaignFaction)
			{
				entry.RevisionFence = m_Controller.AICAI_GraphRevision();
				continue;
			}
			int previous = entry.ActiveTask();
			entry.RevisionFence = m_Controller.AICAI_GraphRevision();
			entry.Retargets++;
			Release(entry);
			entry.Points = null;
			entry.Objective = null;
			entry.Leader = null;
			if (entry.Retargets > 1)
				entry.Returned = true;
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 phase=objectiveRevoked oldOrder=%5 base=%6 revision=%7 replans=%8",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, previous, base.GetCallsign(), entry.RevisionFence, entry.Retargets);
		}
	}

	protected bool CapturePath(AICAI_ConflictSlot entry, vector start, vector target, array<vector> raw)
	{
		int last = raw.Count() - 1;
		bool reversed = vector.Distance(raw[0], target) < vector.Distance(raw[last], target);
		int end = last;
		if (reversed)
			end = 0;
		if (vector.Distance(raw[end], target) > 4)
			return false;
		entry.Points = {};
		for (int step = 0; step < raw.Count(); step++)
		{
			if (reversed)
				entry.Points.Insert(raw[last - step]);
			else
				entry.Points.Insert(raw[step]);
		}
		int first = ClosestSegment(start, entry.Points);
		for (int skip = 0; skip <= first; skip++)
			entry.Points.RemoveOrdered(0);
		entry.Destination = raw[end];
		return true;
	}

	protected int ClosestSegment(vector position, array<vector> points)
	{
		int segment;
		float best = float.MAX;
		for (int index = 0; index + 1 < points.Count(); index++)
		{
			vector delta = points[index + 1] - points[index];
			float squaredLength = delta.LengthSq();
			if (squaredLength <= 0.01)
				continue;
			float fraction = Math.Clamp(vector.Dot(position - points[index], delta) / squaredLength, 0, 1);
			float distance = vector.Distance(position, points[index] + delta * fraction);
			if (distance < best)
			{
				best = distance;
				segment = index;
			}
		}
		return segment;
	}

	protected void ReadMove(AICAI_ConflictSlot entry)
	{
		if (entry.Arrived)
		{
			if (BaseResultCurrent(entry))
				ConfirmBase(entry);
			else if (entry.Leader.GetWorld().GetWorldTime() >= entry.Deadline)
				ReturnToMode(entry, "AICAI_BASE_UNCONFIRMED");
			return;
		}
		AICAI_FootRouteAttempt attempt = m_Orders.ReadFootRouteAttempt(entry.Order);
		if (attempt)
		{
			bool delivered = attempt.GetNumber() == 1 && entry.Points && m_Orders.CompleteFootRoute(entry.Order, attempt, entry.Points);
			if (!delivered && attempt.GetDeadline() == entry.Deadline)
			{
				array<vector> fresh = {};
				AIAgent agent = AICAI_MovementAdapter.FindAgent(entry.Leader);
				delivered = agent && agent.GetMovementComponent()
					&& AICAI_ConflictFootRoute.Build(entry.Leader, agent.GetMovementComponent().GetPathfindingComponent(), attempt.GetDestination(), fresh)
					&& m_Orders.CompleteFootRoute(entry.Order, attempt, fresh);
			}
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 phase=footRoute order=%5 attempt=%6 delivered=%7 start=%8",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, entry.Order, attempt.GetNumber(), delivered, attempt.GetStart());
			if (!delivered)
				m_Orders.RejectFootRoute(entry.Order, attempt);
			entry.Points = null;
		}
		AICAI_OrderSnapshot result;
		if (m_Orders.Read(m_Orders.ScenarioIssuer(), entry.Order, result) != AICAI_OrderRequestResult.Accepted || !result)
		{
			ReturnToMode(entry, "AICAI_RESULT_UNAVAILABLE");
			return;
		}
		if (result.GetStatus() < AICAI_OrderStatus.Succeeded)
			return;
		PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 group=%5 phase=moveTerminal order=%6 base=%7 status=%8 reason=%9",
			m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, entry.Group.GetID().ToString(), entry.Order,
			entry.Objective.GetCallsign(), result.GetStatus(), result.GetReason());
		if (result.GetStatus() != AICAI_OrderStatus.Succeeded)
		{
			PrintFormat("AICAI_CONFLICT match=%1 slot=%2 order=%3 movementReason=%4", m_Epoch, entry.Slot.GetSlotId(), entry.Order, result.GetMovementReason());
			ReturnToMode(entry, "AICAI_FOOT_FAILED");
			return;
		}
		entry.Arrived = true;
		if (BaseResultCurrent(entry))
			ConfirmBase(entry);
	}

	protected bool BaseResultCurrent(AICAI_ConflictSlot entry)
	{
		return entry.Objective.GetFaction() == entry.CampaignFaction
			&& (!entry.RevisionFence || m_Controller.AICAI_GraphRevision() > entry.RevisionFence);
	}

	protected void ConfirmBase(AICAI_ConflictSlot entry)
	{
		Faction owner = entry.Objective.GetFaction();
		if (owner && entry.Leader && !entry.Leader.IsDeleted())
			PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 order=%4 phase=baseConfirmed base=%5 owner=%6 at=%7 revision=%8",
				m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.ActiveTask(), entry.Objective.GetCallsign(), owner.GetFactionKey(),
				entry.Leader.GetOrigin(), m_Controller.AICAI_GraphRevision());
		if (!entry.TransportTrip.IsEmpty())
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=footBaseConfirmed formation=%2 group=%3 base=%4", entry.TransportTrip,
				entry.FormationId, entry.Group.GetID(), entry.Objective.GetCallsign());
		ReturnToMode(entry, "AICAI_BASE_CONFIRMED");
	}

	protected void Release(AICAI_ConflictSlot entry)
	{
		if (entry.Formation)
		{
			m_FormationProvider.Retire(entry.Formation, "AICAI_ASSIGNMENT_RELEASED");
			entry.Formation.Close();
			entry.Formation = null;
			entry.FormationId = 0;
			entry.FormationPaths.Clear();
		}
		if (entry.Order)
			m_Orders.CancelGenerated(entry.Order);
		if (entry.Leader)
			m_Orders.Detach(entry.Leader);
		if (entry.Permit)
			AICAI_ScenarioGroupLocomotion.Release(entry.Group, m_Epoch, entry.Generation, entry.Permit);
		entry.Order = 0;
		entry.Permit = null;
		entry.Arrived = false;
		entry.Claiming = false;
		entry.NativeSuppressed = false;
	}

	protected void ReturnToMode(AICAI_ConflictSlot entry, string reason)
	{
		int order = entry.ActiveTask();
		int previousRevision = entry.AssignmentRevision;
		Release(entry);
		entry.Returned = true;
		bool assigned;
		if (entry.Slot.GetTargetKind() == AICF_EOrderTargetKind.POSITION)
			assigned = m_Planner.RebuildCurrentOrder(entry.Slot, entry.CampaignFaction, reason);
		else
			assigned = m_Controller.AICAI_ReturnToMode(entry.Slot, entry.CampaignFaction, reason);
		PrintFormat("AICAI_CONFLICT match=%1 faction=%2 slot=%3 generation=%4 group=%5 phase=returned assigned=%6 reason=%7",
			m_Epoch, entry.CampaignFaction.GetFactionKey(), entry.Slot.GetSlotId(), entry.Generation, entry.Group.GetID(), assigned, reason);
		PrintFormat("AICAI_CONFLICT match=%1 slot=%2 phase=nextDecision completedOrder=%3 previousAssignment=%4 nextAssignment=%5 nativeWaypoint=%6",
			m_Epoch, entry.Slot.GetSlotId(), order, previousRevision, entry.Slot.GetStrategicAssignmentRevision(), entry.Slot.GetWaypoint() != null);
	}

	void Retire(EntityID group)
	{
		AICAI_ConflictSlot entry = m_Selected.Get(group);
		if (!entry)
			return;
		Release(entry);
		m_Selected.Remove(group);
	}

	void Shutdown()
	{
		GetGame().GetCallqueue().Remove(Update);
		foreach (EntityID group, AICAI_ConflictSlot entry : m_Selected)
			Release(entry);
		if (m_FormationProvider)
			m_FormationProvider.Stop();
		m_Selected.Clear();
		m_Orders.Shutdown();
	}
}

modded class AICF_MatchController
{
	protected ref AICAI_ConflictRuntime m_AICAI_Runtime;

	int AICAI_ConflictMatchEpoch()
	{
		if (m_AICAI_Runtime)
			return m_AICAI_Runtime.GetMatchEpoch();
		return 0;
	}

	override protected bool BindManagedGroup(AICF_FactionState factionState, SCR_CampaignFaction faction, AICF_GroupSlot slot, SCR_AIGroup group, string deploymentKind)
	{
		bool added;
		if (m_OrderPlanner && AICAI_ConflictRuntime.Select(slot, faction))
		{
			if (!m_AICAI_Runtime)
				m_AICAI_Runtime = new AICAI_ConflictRuntime(this, m_OrderPlanner);
			added = m_AICAI_Runtime.Add(factionState, faction, slot, group);
		}
		bool bound = super.BindManagedGroup(factionState, faction, slot, group, deploymentKind);
		if (!bound && added)
			m_AICAI_Runtime.Retire(group.GetID());
		return bound;
	}

	void AICAI_DeploymentReady(AICF_GroupSlot slot)
	{
		if (m_AICAI_Runtime)
			m_AICAI_Runtime.Ready(slot);
	}

	bool AICAI_ReturnToMode(AICF_GroupSlot slot, SCR_CampaignFaction faction, string reason)
	{
		return slot && slot.IsCombatReady() && AssignFactionStrategicOrder(slot, faction, reason);
	}

	bool AICAI_OwnsWaypoint(AICF_GroupSlot slot)
	{
		return m_AICAI_Runtime && m_AICAI_Runtime.OwnsWaypoint(slot);
	}

	override protected bool HasIndependentInfantryTask(AICF_GroupSlot slot)
	{
		return (m_AICAI_Runtime && m_AICAI_Runtime.HasLiveAssignment(slot)) || super.HasIndependentInfantryTask(slot);
	}

	SCR_CampaignFaction AICAI_OtherFaction(SCR_CampaignFaction faction)
	{
		if (faction == m_USFaction)
			return m_USSRFaction;
		if (faction == m_USSRFaction)
			return m_USFaction;
		return null;
	}

	int AICAI_GraphRevision()
	{
		if (!m_ObjectiveGraph)
			return 0;
		return m_ObjectiveGraph.GetRevision();
	}

	override protected void OnBaseFactionChanged(SCR_MilitaryBaseComponent rawBase, Faction newFaction)
	{
		if (m_AICAI_Runtime && !m_bStopped && Replication.IsServer())
		{
			SCR_CampaignMilitaryBaseComponent base = SCR_CampaignMilitaryBaseComponent.Cast(rawBase);
			if (base && base.GetOwner() && base.IsInitialized())
			{
				FactionKey newOwner = "NONE";
				if (newFaction)
					newOwner = newFaction.GetFactionKey();
				if (GetCachedBaseOwner(base) != newOwner)
					m_AICAI_Runtime.BaseChanged(base, newFaction);
			}
		}
		super.OnBaseFactionChanged(rawBase, newFaction);
	}

	override protected void OnGroupEmpty(AIGroup rawGroup)
	{
		if (m_AICAI_Runtime && rawGroup)
			m_AICAI_Runtime.Retire(rawGroup.GetID());
		super.OnGroupEmpty(rawGroup);
	}

	override protected void Stop(bool cleanupEntities)
	{
		if (m_AICAI_Runtime)
		{
			m_AICAI_Runtime.Shutdown();
			m_AICAI_Runtime = null;
		}
		super.Stop(cleanupEntities);
	}
}

modded class AICF_OrderPlanner
{
	protected bool AICAI_DeferNativeWaypoint(AICF_GroupSlot slot)
	{
		AICF_MatchController controller = AICF_MatchController.GetActiveController();
		return controller && controller.AICAI_OwnsWaypoint(slot);
	}

	override bool HoldInfantryForMuster(AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		if (AICAI_DeferNativeWaypoint(slot))
			return false;
		return super.HoldInfantryForMuster(slot, faction);
	}

	override protected bool ReplaceOrder(AICF_GroupSlot slot, SCR_CampaignFaction faction, SCR_CampaignMilitaryBaseComponent target,
		string reason, string posture, string trigger, bool loneSurvivorRetreat = false,
		AICF_EStrategicDecisionAuthority decisionAuthority = AICF_EStrategicDecisionAuthority.AI_COMMANDER,
		bool systemHold = false, bool updateStrategicIntent = true, bool recoverStuckRoute = false)
	{
		if (AICAI_DeferNativeWaypoint(slot))
			return false;
		return super.ReplaceOrder(slot, faction, target, reason, posture, trigger, loneSurvivorRetreat, decisionAuthority,
			systemHold, updateStrategicIntent, recoverStuckRoute);
	}

	override protected bool ReplacePointOrder(AICF_GroupSlot slot, SCR_CampaignFaction faction, vector targetPosition,
		string reason, string trigger, AICF_EStrategicDecisionAuthority decisionAuthority, bool updateStrategicIntent = true)
	{
		if (AICAI_DeferNativeWaypoint(slot))
			return false;
		return super.ReplacePointOrder(slot, faction, targetPosition, reason, trigger, decisionAuthority, updateStrategicIntent);
	}
}

modded class AICF_GroupSlot
{
	override bool CommitDeploymentReady()
	{
		bool committed = super.CommitDeploymentReady();
		AICF_MatchController controller = AICF_MatchController.GetActiveController();
		if (committed && controller)
			controller.AICAI_DeploymentReady(this);
		return committed;
	}
}
