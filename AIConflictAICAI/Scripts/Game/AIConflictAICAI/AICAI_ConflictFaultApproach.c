// Initial setup for the isolated owner-foot acceptance run. The stock planner owns both assignments.
class AICAI_ConflictFaultApproach
{
	static const int ARM_WINDOW_MS = 315000;
	protected static const float HANDOFF_RANGE = 55;
	protected static const float MIN_NATIVE_WALK = 12;
	protected static const vector NORTH_HQ = "1157.67 1.156 3282.46";
	protected static const vector SOUTH_HQ = "1621.77 4.045 902.667";
	protected static AICF_MatchController s_Match;
	protected static AICF_GroupSlot s_Slot;
	protected static SCR_CampaignMilitaryBaseComponent s_Target, s_Headquarters;
	protected static SCR_CampaignFaction s_Faction;
	protected static SCR_AIGroup s_Group;
	protected static Faction s_PreviousOwner;
	protected static ChimeraCharacter s_Bot;
	protected static RplId s_GroupRpl;
	protected static vector s_LastPosition;
	protected static float s_Walked;
	protected static int s_LastAt, s_LastReport;
	protected static int s_ExpectedInitialRevision, s_AssignmentRevision, s_IntentRevision;
	protected static bool s_TransferReported;

	static bool Enabled(out string side, out string targetParam)
	{
		if (!GetGame() || !Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated)
			return false;
		string world = GetGame().GetWorldFile();
		if (world != "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent" && world != "worlds/MP/CTI_Campaign_Arland.ent")
			return false;
		string variant, own, fault, approach, slot, from, to, roster, transport;
		if (!System.GetCLIParam("aicfScenarioVariant", variant) || variant != "Stock"
			|| !System.GetCLIParam("aicfOwnBots", own) || own != "on"
			|| !System.GetCLIParam("aicfOwnFault", fault) || fault != "owner-foot"
			|| !System.GetCLIParam("aicfOwnFaultApproach", approach) || approach != "on")
			return false;
		if (!System.GetCLIParam("aicfOwnFaultSide", side) || (side != "US" && side != "USSR")
			|| !System.GetCLIParam("aicfOwnFaultSlot", slot) || slot != "0"
			|| !System.GetCLIParam("aicfOwnFaultFrom", from) || from != "FIA"
			|| !System.GetCLIParam("aicfOwnFaultTo", to) || to != side)
			return false;
		if (!System.GetCLIParam("aicfOwnInitialRoster", roster) || roster != "1"
			|| (System.GetCLIParam("aicfOwnTransport", transport) && transport == "on"))
			return false;
		return System.GetCLIParam("aicfOwnFaultBase", targetParam)
			&& (targetParam == "assigned" || (targetParam.ToInt() > 0 && string.Format("%1", targetParam.ToInt()) == targetParam));
	}

	static void SelectInitial(AICF_AdaptiveDecision decision, AICF_GroupSlot slot, SCR_CampaignFaction faction,
		AICF_ObjectiveGraph graph, AICF_TargetSelector selector, SCR_CampaignMilitaryBaseComponent excluded)
	{
		if (!decision || !slot || slot.GetSlotId() != 0 || slot.GetSpawnGeneration() != 1
			|| slot.GetRole() != AICF_EGroupRole.ATTACK || slot.GetDesiredSize() != 1 || !faction || !graph || !selector)
			return;
		string side, targetParam;
		if (!Enabled(side, targetParam) || faction.GetFactionKey() != side || !decision.IsCurrent(slot, faction, graph))
			return;
		AICF_MatchController matchController = AICF_MatchController.GetActiveController();
		if (!matchController || (s_Slot && s_Match == matchController))
			return;
		SCR_CampaignMilitaryBaseComponent headquarters = faction.GetMainBase();
		if (!headquarters || !headquarters.GetOwner() || !headquarters.IsHQ() || headquarters.GetFaction() != faction)
			return;
		int revision = slot.GetStrategicAssignmentRevision();
		bool initial = revision == 0 && !excluded;
		bool replaceInitialHold = IsInitialHeadquartersHold(slot, headquarters) && excluded == headquarters;
		if (!initial && !replaceInitialHold)
			return;
		SCR_CampaignMilitaryBaseComponent target = ReadObjective(headquarters, faction, graph, selector, targetParam);
		if (!target)
			return;
		SCR_AIGroup group = slot.GetGroup();
		RplComponent network = RplComponent.Cast(group.FindComponent(RplComponent));
		ChimeraCharacter bot = ChimeraCharacter.Cast(AICF_GroupRuntime.ResolveAliveLeader(group));
		if (!network || !network.IsMaster() || !network.Id().IsValid() || group.GetPlayerCount() != 0 || group.GetAgentsCount() != 1
			|| !bot || !bot.FindComponent(AICAI_LocomotionComponent) || !AICAI_MovementAdapter.HasAuthority(bot))
			return;
		s_Match = matchController;
		s_Slot = slot;
		s_Target = target;
		s_Headquarters = headquarters;
		s_Faction = faction;
		s_Group = group;
		s_PreviousOwner = target.GetFaction();
		s_Bot = bot;
		s_GroupRpl = network.Id();
		s_ExpectedInitialRevision = revision + 1;
		s_AssignmentRevision = 0;
		s_IntentRevision = 0;
		s_Walked = 0;
		s_LastAt = 0;
		s_LastReport = 0;
		s_TransferReported = false;
		decision.m_Target = target;
		decision.m_sPosture = "ATTACK_PRIMARY";
		decision.m_sReason = "AICAI_OWNER_FOOT_SETUP";
		PrintFormat("AICAI_CONFLICT_FAULT_APPROACH stage=initialChoice faction=%1 slot=0 generation=1 group=%2 hq=%3 base=%4 graph=%5 from=%6 to=%7",
			side, s_GroupRpl.AsString(), headquarters.GetCallsign(), target.GetCallsign(), graph.GetRevision(), bot.GetOrigin(), target.GetOwner().GetOrigin());
	}

	static void ObserveNativeRevision(AICF_GroupSlot slot)
	{
		if (!slot || slot != s_Slot || AICF_MatchController.GetActiveController() != s_Match || slot.GetGroup() != s_Group
			|| slot.GetSpawnGeneration() != 1 || slot.GetTargetBase() != s_Target || slot.GetStrategicIntentTargetBase() != s_Target
			|| slot.GetStrategicIntentAuthority() != AICF_EStrategicDecisionAuthority.AI_COMMANDER)
			return;
		int assignment = slot.GetStrategicAssignmentRevision();
		int intent = slot.GetStrategicIntentRevision();
		if (!s_AssignmentRevision)
		{
			if (assignment != s_ExpectedInitialRevision || intent <= 0)
				return;
			s_IntentRevision = intent;
		}
		else if (assignment != s_AssignmentRevision + 1 || intent != s_IntentRevision)
			return;
		s_AssignmentRevision = assignment;
	}

	static bool KeepPeriodicAssignment(AICF_GroupSlot slot, SCR_CampaignFaction faction, AICF_OrderPlanner planner)
	{
		if (!s_AssignmentRevision || !slot || slot != s_Slot || faction != s_Faction
			|| AICF_MatchController.GetActiveController() != s_Match)
			return false;
		AICAI_ConflictFaultProbe probe = AICAI_ConflictFaultProbe.Current();
		if (!probe || !probe.AICAI_HasOwnerApproachWindow())
			return false;
		if (slot.GetSpawnGeneration() != 1 || !slot.IsCombatReady() || slot.GetGroup() != s_Group || s_Group.IsDeleted()
			|| s_Group.GetFaction() != faction || s_Group.GetPlayerCount() != 0 || s_Group.GetAgentsCount() != 1
			|| slot.GetRosterMember(0) != s_Bot || !AICAI_MovementAdapter.HasAuthority(s_Bot))
			return false;
		if (slot.GetStrategicAssignmentRevision() != s_AssignmentRevision || slot.GetStrategicIntentRevision() != s_IntentRevision
			|| slot.GetTargetBase() != s_Target || slot.GetStrategicIntentTargetBase() != s_Target || !slot.IsStrategicIntentRoleCurrent()
			|| slot.GetDecisionAuthority() != AICF_EStrategicDecisionAuthority.AI_COMMANDER)
			return false;
		if (!s_PreviousOwner || s_PreviousOwner.GetFactionKey() != "FIA" || s_Target.GetFaction() != s_PreviousOwner
			|| s_Target.IsBeingCaptured() || s_Target.GetCaptureState() != SCR_EBaseCaptureState.NONE || !s_Target.IsValidTarget(faction))
			return false;
		if (faction.GetMainBase() != s_Headquarters || s_Headquarters.GetFaction() != faction || !s_Headquarters.GetSpawnPoint())
			return false;
		RplComponent network = RplComponent.Cast(s_Group.FindComponent(RplComponent));
		if (!network || !network.IsMaster() || network.Id() != s_GroupRpl || !planner || !planner.IsOrderValid(slot, faction))
			return false;
		PrintFormat("AICAI_CONFLICT_FAULT_APPROACH stage=periodicReconcileHeld faction=%1 group=%2 base=%3 revision=%4 intent=%5",
			faction.GetFactionKey(), s_GroupRpl.AsString(), s_Target.GetCallsign(), s_AssignmentRevision, s_IntentRevision);
		return true;
	}

	static bool IsInitialHeadquartersHold(AICF_GroupSlot slot, SCR_CampaignMilitaryBaseComponent headquarters)
	{
		return slot && headquarters && slot.GetSpawnGeneration() == 1 && slot.GetStrategicAssignmentRevision() == 1
			&& slot.GetTargetBase() == headquarters && slot.GetOperationalPosture() == "AREA_SECURITY" && !slot.HasPlayerStrategicIntent();
	}

	static SCR_CampaignMilitaryBaseComponent ReadObjective(SCR_CampaignMilitaryBaseComponent headquarters,
		SCR_CampaignFaction faction, AICF_ObjectiveGraph graph, AICF_TargetSelector selector, string targetParam)
	{
		if (!headquarters.GetOwner() || !headquarters.IsHQ() || headquarters.GetFaction() != faction)
			return null;
		vector origin = headquarters.GetOwner().GetOrigin();
		string name;
		if (vector.DistanceSqXZ(origin, NORTH_HQ) <= 1024)
			name = "#AR-Campaign_Arland_MapLocation_Airport";
		else if (vector.DistanceSqXZ(origin, SOUTH_HQ) <= 1024)
			name = "#AR-MapLocation_MossHill";
		else
			return null;
		int home = graph.FindNodeId(headquarters);
		if (home < 0)
			return null;
		AICF_ObjectiveNode homeNode = graph.GetNode(home);
		if (!homeNode)
			return null;
		array<int> nativeTargets = {};
		selector.CollectAttackNodes(graph, faction, nativeTargets);
		SCR_CampaignMilitaryBaseComponent match;
		foreach (int id : homeNode.GetOutgoingNodeIds())
		{
			AICF_ObjectiveNode node = graph.GetNode(id);
			if (!node || !node.IsObjective() || !nativeTargets.Contains(id))
				continue;
			SCR_CampaignMilitaryBaseComponent base = node.GetBase();
			if (!base || !base.GetOwner() || !base.IsInitialized() || base.IsHQ() || base.GetBaseName() != name
				|| base.GetType() != SCR_ECampaignBaseType.BASE || base.IsBeingCaptured() || !base.IsValidTarget(faction))
				continue;
			Faction owner = base.GetFaction();
			if (!owner || owner.GetFactionKey() != "FIA" || (targetParam != "assigned" && base.GetCallsign() != targetParam.ToInt()))
				continue;
			if (match)
				return null;
			match = base;
		}
		return match;
	}

	static bool HasPhysicalApproach(AICAI_ConflictSlot entry)
	{
		if (AICF_MatchController.GetActiveController() != s_Match || entry.Slot != s_Slot)
			return true;
		if (entry.Generation != 1 || !entry.Group || entry.Slot.GetTargetBase() != s_Target
			|| entry.Slot.GetRosterMember(0) != s_Bot || !AICAI_MovementAdapter.HasAuthority(s_Bot))
			return false;
		RplComponent network = RplComponent.Cast(entry.Group.FindComponent(RplComponent));
		AIWaypoint waypoint = entry.Slot.GetWaypoint();
		if (!network || !network.IsMaster() || network.Id() != s_GroupRpl || !waypoint || entry.Group.GetCurrentWaypoint() != waypoint)
			return false;
		AIAgent agent = AICAI_MovementAdapter.FindAgent(s_Bot);
		if (!agent || !agent.GetMovementComponent() || agent.GetParentGroup() != entry.Group)
			return false;
		int now = System.GetTickCount();
		vector at = s_Bot.GetOrigin();
		float remaining = vector.DistanceXZ(at, waypoint.GetOrigin());
		if (s_LastAt && now - s_LastAt >= 250)
		{
			float step = vector.DistanceXZ(at, s_LastPosition);
			float seconds = (now - s_LastAt) * 0.001;
			if (seconds <= 2 && step <= 0.5 + 7.5 * seconds)
				s_Walked += step;
			else
				s_Walked = 0;
			s_LastPosition = at;
			s_LastAt = now;
		}
		if (!s_LastAt)
		{
			s_LastPosition = at;
			s_LastAt = now;
		}
		bool ready = s_Walked >= MIN_NATIVE_WALK && remaining >= 8 && remaining <= HANDOFF_RANGE;
		if (!s_LastReport || now - s_LastReport >= 5000 || (ready && !s_TransferReported))
		{
			array<vector> path = {};
			agent.GetMovementComponent().GetCurrentPath(path);
			PrintFormat("AICAI_CONFLICT_FAULT_APPROACH stage=nativeWalk group=%1 base=%2 revision=%3 walked=%4 remaining=%5 nativePoints=%6 transferReady=%7 at=%8",
				s_GroupRpl.AsString(), s_Target.GetCallsign(), entry.Slot.GetStrategicAssignmentRevision(), s_Walked, remaining, path.Count(), ready, at);
			s_LastReport = now;
			s_TransferReported = s_TransferReported || ready;
		}
		return ready;
	}
}

modded class AICF_AdaptiveCommanderPolicy
{
	override AICF_AdaptiveDecision Select(AICF_GroupSlot slot, SCR_CampaignMilitaryBaseComponent excluded = null)
	{
		AICF_AdaptiveDecision decision = super.Select(slot, excluded);
		AICAI_ConflictFaultApproach.SelectInitial(decision, slot, m_Faction, m_Graph, m_Selector, excluded);
		return decision;
	}
}

modded class AICF_AICommander
{
	override bool ReconcileStrategicOrder(AICF_GroupSlot slot, string reason, int minimumDwellMs, int stableCandidateMs,
		bool waypointSuspendedByVehicle = false)
	{
		if (reason == "COMMANDER_REPLAN" && !waypointSuspendedByVehicle
			&& AICAI_ConflictFaultApproach.KeepPeriodicAssignment(slot, GetFaction(), m_OrderPlanner))
			return false;
		return super.ReconcileStrategicOrder(slot, reason, minimumDwellMs, stableCandidateMs, waypointSuspendedByVehicle);
	}
}

modded class AICF_GroupSlot
{
	override void RecordStrategicAssignment(SCR_CampaignMilitaryBaseComponent targetBase, string posture)
	{
		super.RecordStrategicAssignment(targetBase, posture);
		AICAI_ConflictFaultApproach.ObserveNativeRevision(this);
	}

	override void RecordRuntimeWaypointReplacement()
	{
		super.RecordRuntimeWaypointReplacement();
		AICAI_ConflictFaultApproach.ObserveNativeRevision(this);
	}
}

modded class AICAI_ConflictRuntime
{
	override protected void TryAcquire(AICAI_ConflictSlot entry)
	{
		if (AICAI_ConflictFaultApproach.HasPhysicalApproach(entry))
			super.TryAcquire(entry);
	}
}

modded class AICF_MatchController
{
	protected bool m_AICAI_OwnerApproachFallbackOffered;

	override protected void TryLogRosterReady()
	{
		super.TryLogRosterReady();
		if (!m_bRosterReady || m_AICAI_OwnerApproachFallbackOffered)
			return;
		string side, targetParam;
		if (!AICAI_ConflictFaultApproach.Enabled(side, targetParam))
			return;
		m_AICAI_OwnerApproachFallbackOffered = true;
		AICF_FactionState state = m_USSRState;
		SCR_CampaignFaction faction = m_USSRFaction;
		if (side == "US")
		{
			state = m_USState;
			faction = m_USFaction;
		}
		if (!state || !faction)
			return;
		AICF_GroupSlot slot = state.GetSlot(0);
		SCR_CampaignMilitaryBaseComponent headquarters = faction.GetMainBase();
		if (!AICAI_ConflictFaultApproach.IsInitialHeadquartersHold(slot, headquarters) || !m_ObjectiveGraph || !m_TargetSelector)
			return;
		SCR_CampaignMilitaryBaseComponent target = AICAI_ConflictFaultApproach.ReadObjective(headquarters, faction, m_ObjectiveGraph, m_TargetSelector, targetParam);
		if (!target)
		{
			PrintFormat("AICAI_CONFLICT_FAULT_APPROACH stage=replaceInitialHold faction=%1 result=NO_NATIVE_TARGET", side);
			return;
		}
		bool assigned = AssignFactionStrategicOrder(slot, faction, "AICAI_OWNER_FOOT_SETUP", headquarters);
		PrintFormat("AICAI_CONFLICT_FAULT_APPROACH stage=replaceInitialHold faction=%1 assigned=%2 revision=%3 base=%4",
			side, assigned && slot.GetTargetBase() == target, slot.GetStrategicAssignmentRevision(), target.GetCallsign());
	}
}
