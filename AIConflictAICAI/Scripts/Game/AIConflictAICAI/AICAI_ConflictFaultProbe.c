class AICAI_ConflictFaultProbe : Managed
{
	protected static ref AICAI_ConflictFaultProbe s_Probe;
	protected static const int ARM_TIMEOUT_MS = 150000;
	protected static const int RESULT_TIMEOUT_MS = 90000;
	protected static const int QUIET_MS = 1800;
	protected AICF_MatchController m_Match;
	protected AICF_GroupSlot m_Slot;
	protected SCR_AIGroup m_Group;
	protected SCR_CampaignMilitaryBaseComponent m_Base;
	protected SCR_CampaignFaction m_Receiver;
	protected Faction m_PreviousOwner;
	protected string m_Run, m_Case, m_Side, m_ExpectedFrom, m_ExpectedTo;
	protected EntityID m_GroupId;
	protected RplId m_GroupRpl;
	protected int m_Callsign, m_ArmedAt, m_InjectedAt, m_ReplayedAt, m_OpenedAt;
	protected int m_Epoch, m_Generation, m_PreviousRevision, m_PreviousGraph;
	protected int m_NextRevision, m_StrategicDecisions, m_NativeReplacements, m_OwnerEvents;
	protected int m_ArmTimeoutMs = ARM_TIMEOUT_MS;
	protected bool m_NewWaypointSeen, m_Closed;

	static AICAI_ConflictFaultProbe Current()
	{
		if (!s_Probe || s_Probe.m_Closed || AICF_MatchController.GetActiveController() != s_Probe.m_Match)
			return null;
		return s_Probe;
	}

	static void Open(AICF_MatchController match)
	{
		string testCase, side, rawSlot, rawBase, run, variant, own, from, to;
		if (s_Probe || !match || !Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated
			|| !System.GetCLIParam("aicfOwnFault", testCase))
			return;
		if (!GetGame() || !System.GetCLIParam("aicfScenarioVariant", variant) || variant != "Stock"
			|| !System.GetCLIParam("aicfOwnBots", own) || own != "on")
			return;
		string world = GetGame().GetWorldFile();
		if (world != "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent" && world != "worlds/MP/CTI_Campaign_Arland.ent")
			return;
		if (!System.GetCLIParam("aicaiLocoRun", run) || run.IsEmpty()
			|| !System.GetCLIParam("aicfOwnFaultSide", side) || (side != "US" && side != "USSR")
			|| !System.GetCLIParam("aicfOwnFaultSlot", rawSlot) || rawSlot != "0"
			|| !System.GetCLIParam("aicfOwnFaultBase", rawBase)
			|| (rawBase != "assigned" && (rawBase.ToInt() <= 0 || string.Format("%1", rawBase.ToInt()) != rawBase))
			|| (testCase != "owner-foot" && testCase != "vehicle-loss"))
		{
			PrintFormat("AICAI_CONFLICT_FAULT run=%1 case=%2 result=INVALID_SCOPE passed=0", run, testCase);
			return;
		}
		if (testCase == "owner-foot")
		{
			if (!System.GetCLIParam("aicfOwnFaultFrom", from) || !System.GetCLIParam("aicfOwnFaultTo", to)
				|| (from != "US" && from != "USSR" && from != "FIA") || (to != "US" && to != "USSR") || from == to)
			{
				PrintFormat("AICAI_CONFLICT_FAULT run=%1 case=%2 result=INVALID_OWNER_PAIR passed=0", run, testCase);
				return;
			}
			s_Probe = new AICAI_ConflictFaultFoot();
		}
		else
		{
			string transport;
			if (!System.GetCLIParam("aicfOwnTransport", transport) || transport != "on")
			{
				PrintFormat("AICAI_CONFLICT_FAULT run=%1 case=%2 result=TRANSPORT_DISABLED passed=0", run, testCase);
				return;
			}
			s_Probe = new AICAI_ConflictFaultRoad();
		}
		s_Probe.m_Match = match;
		s_Probe.m_Run = run;
		s_Probe.m_Case = testCase;
		s_Probe.m_Side = side;
		s_Probe.m_ExpectedFrom = from;
		s_Probe.m_ExpectedTo = to;
		s_Probe.m_Callsign = rawBase.ToInt();
		string approachSide, approachTarget;
		if (AICAI_ConflictFaultApproach.Enabled(approachSide, approachTarget))
			s_Probe.m_ArmTimeoutMs = AICAI_ConflictFaultApproach.ARM_WINDOW_MS;
		s_Probe.m_OpenedAt = System.GetTickCount();
		GetGame().GetCallqueue().CallLater(s_Probe.Tick, 150, true);
		PrintFormat("%1 stage=configured side=%2 slot=0 base=%3 from=%4 to=%5", s_Probe.Prefix(), side, s_Probe.m_Callsign, from, to);
	}

	static void Close(AICF_MatchController match)
	{
		if (!s_Probe || s_Probe.m_Match != match)
			return;
		if (!s_Probe.m_Closed)
			s_Probe.Finish(false, "MATCH_ENDED");
		s_Probe = null;
	}

	protected string Prefix()
	{
		return string.Format("AICAI_CONFLICT_FAULT run=%1 case=%2", m_Run, m_Case);
	}

	bool AICAI_HasOwnerApproachWindow()
	{
		return m_Case == "owner-foot" && !m_Closed && !m_InjectedAt && m_OpenedAt > 0
			&& System.GetTickCount() - m_OpenedAt < m_ArmTimeoutMs;
	}

	protected bool Scope(AICF_GroupSlot slot, SCR_CampaignFaction faction, SCR_CampaignMilitaryBaseComponent base)
	{
		if (m_Closed || m_ArmedAt || !m_Match.AICAI_FaultMatchLive() || !slot || !faction || !base)
			return false;
		if (faction.GetFactionKey() != m_Side || slot.GetSlotId() != 0 || !slot.IsCombatReady()
			|| slot.GetTargetKind() != AICF_EOrderTargetKind.BASE || slot.GetTargetBase() != base)
			return false;
		SCR_AIGroup group = slot.GetGroup();
		if (!group || group.GetFaction() != faction || group.GetPlayerCount() != 0 || m_Match.FindManagedInfantrySlot(group) != slot)
			return false;
		if ((m_Callsign > 0 && base.GetCallsign() != m_Callsign)
			|| !base.GetOwner() || !base.IsInitialized() || m_Match.AICAI_FaultBase(base.GetCallsign()) != base)
			return false;
		return AICAI_ConflictRuntime.Select(slot, faction);
	}

	protected bool Arm(AICF_GroupSlot slot, SCR_CampaignFaction faction, SCR_CampaignMilitaryBaseComponent base)
	{
		if (!Scope(slot, faction, base))
			return false;
		m_Callsign = base.GetCallsign();
		SCR_AIGroup group = slot.GetGroup();
		RplComponent rpl = RplComponent.Cast(group.FindComponent(RplComponent));
		int epoch = m_Match.AICAI_ConflictMatchEpoch();
		if (!rpl || !rpl.IsMaster() || !rpl.Id().IsValid() || epoch <= 0 || slot.GetStrategicAssignmentRevision() <= 0)
			return false;
		m_Slot = slot;
		m_Group = group;
		m_Base = base;
		m_GroupId = group.GetID();
		m_GroupRpl = rpl.Id();
		m_Epoch = epoch;
		m_Generation = slot.GetSpawnGeneration();
		m_PreviousRevision = slot.GetStrategicAssignmentRevision();
		m_PreviousGraph = m_Match.AICAI_GraphRevision();
		m_PreviousOwner = base.GetFaction();
		m_ArmedAt = System.GetTickCount();
		PrintFormat("%1 stage=armed match=%2 group=%3 groupRpl=%4 generation=%5 assignment=%6 graph=%7 base=%8",
			Prefix(), m_Epoch, m_GroupId, m_GroupRpl.AsString(), m_Generation, m_PreviousRevision, m_PreviousGraph, m_Callsign);
		return true;
	}

	protected bool SameGroup()
	{
		if (!m_Match.AICAI_FaultMatchLive() || m_Match.AICAI_ConflictMatchEpoch() != m_Epoch || !m_Slot || !m_Group
			|| m_Group.IsDeleted() || m_Slot.GetGroup() != m_Group || m_Group.GetID() != m_GroupId
			|| m_Slot.GetSpawnGeneration() != m_Generation || m_Match.FindManagedInfantrySlot(m_Group) != m_Slot
			|| m_Group.GetPlayerCount() != 0)
			return false;
		RplComponent rpl = RplComponent.Cast(m_Group.FindComponent(RplComponent));
		return rpl && rpl.IsMaster() && rpl.Id() == m_GroupRpl;
	}

	void NativeBaseEvent(SCR_CampaignMilitaryBaseComponent base, Faction owner)
	{
		if (m_Case != "owner-foot" || !m_InjectedAt || base != m_Base || owner != m_Receiver || base.GetFaction() != owner)
			return;
		m_OwnerEvents++;
		PrintFormat("%1 stage=ownerEvent number=%2 base=%3 owner=%4", Prefix(), m_OwnerEvents, m_Callsign, owner.GetFactionKey());
	}

	void NativeDecision(AICF_GroupSlot slot, bool strategic)
	{
		if (!m_InjectedAt || slot != m_Slot || !SameGroup() || slot.GetStrategicAssignmentRevision() <= m_PreviousRevision)
			return;
		if (strategic)
			m_StrategicDecisions++;
		else
			m_NativeReplacements++;
		m_NextRevision = slot.GetStrategicAssignmentRevision();
		AIWaypoint waypoint = slot.GetWaypoint();
		if (waypoint && !waypoint.IsDeleted())
		{
			array<AIWaypoint> queue = {};
			m_Group.GetWaypoints(queue);
			m_NewWaypointSeen = m_NewWaypointSeen || m_Group.GetCurrentWaypoint() == waypoint || queue.Contains(waypoint);
		}
		PrintFormat("%1 stage=nativeDecision revision=%2 strategic=%3 decisions=%4 replacements=%5 waypoint=%6 graph=%7",
			Prefix(), m_NextRevision, strategic, m_StrategicDecisions, m_NativeReplacements, m_NewWaypointSeen, m_Match.AICAI_GraphRevision());
	}

	void Tick()
	{
		if (m_Closed)
			return;
		if (!m_Match.AICAI_FaultMatchLive())
		{
			Finish(false, "MATCH_CHANGED");
			return;
		}
		int now = System.GetTickCount();
		if (!m_ArmedAt)
		{
			if (now - m_OpenedAt >= m_ArmTimeoutMs)
				Finish(false, "NO_ELIGIBLE_ACTIVE_ASSIGNMENT");
			return;
		}
		if (!SameGroup() || AICF_GroupRuntime.CountAliveAgents(m_Group) < 1)
		{
			Finish(false, "GROUP_UNAVAILABLE");
			return;
		}
		if (now - m_ArmedAt >= RESULT_TIMEOUT_MS)
		{
			Finish(false, "POSTCONDITIONS_TIMEOUT");
			return;
		}
		CheckResult(now);
	}

	protected void CheckResult(int now) {}
	protected void DropEvidenceReferences() {}

	protected void Finish(bool result, string reason)
	{
		if (m_Closed)
			return;
		m_Closed = true;
		GetGame().GetCallqueue().Remove(Tick);
		PrintFormat("%1 stage=summary match=%2 group=%3 oldRevision=%4 nextRevision=%5 ownerEvents=%6 decisions=%7 replacements=%8",
			Prefix(), m_Epoch, m_GroupRpl.AsString(), m_PreviousRevision, m_NextRevision, m_OwnerEvents, m_StrategicDecisions, m_NativeReplacements);
		PrintFormat("%1 result=%2 passed=%3", Prefix(), reason, result);
		DropEvidenceReferences();
	}
}

modded class AICF_MatchController
{
	override protected void TryLogRosterReady()
	{
		super.TryLogRosterReady();
		if (m_bRosterReady)
			AICAI_ConflictFaultProbe.Open(this);
	}

	override protected void OnBaseFactionChanged(SCR_MilitaryBaseComponent rawBase, Faction newFaction)
	{
		super.OnBaseFactionChanged(rawBase, newFaction);
		AICAI_ConflictFaultProbe probe = AICAI_ConflictFaultProbe.Current();
		if (probe)
			probe.NativeBaseEvent(SCR_CampaignMilitaryBaseComponent.Cast(rawBase), newFaction);
	}

	override protected void Stop(bool cleanupEntities)
	{
		AICAI_ConflictFaultProbe.Close(this);
		super.Stop(cleanupEntities);
	}

	bool AICAI_FaultMatchLive()
	{
		return Replication.IsServer() && AICF_MatchController.GetActiveController() == this
			&& !m_bStopped && m_Campaign && m_Campaign.IsRunning();
	}

	SCR_CampaignMilitaryBaseComponent AICAI_FaultBase(int callsign)
	{
		if (!m_Campaign || !m_Campaign.GetBaseManager())
			return null;
		return m_Campaign.GetBaseManager().FindBaseByCallsign(callsign);
	}

	SCR_CampaignFaction AICAI_FaultFaction(string side)
	{
		if (m_USFaction && m_USFaction.GetFactionKey() == side)
			return m_USFaction;
		if (m_USSRFaction && m_USSRFaction.GetFactionKey() == side)
			return m_USSRFaction;
		return null;
	}

	AICF_TransportTrip AICAI_FaultNativeTrip(AICF_GroupSlot slot)
	{
		if (slot && m_VehicleCoordinator)
			return m_VehicleCoordinator.GetTrip(slot);
		return null;
	}
}

modded class AICF_GroupSlot
{
	override void RecordStrategicAssignment(SCR_CampaignMilitaryBaseComponent targetBase, string posture)
	{
		super.RecordStrategicAssignment(targetBase, posture);
		AICAI_ConflictFaultProbe probe = AICAI_ConflictFaultProbe.Current();
		if (probe)
			probe.NativeDecision(this, true);
	}

	override void RecordRuntimeWaypointReplacement()
	{
		super.RecordRuntimeWaypointReplacement();
		AICAI_ConflictFaultProbe probe = AICAI_ConflictFaultProbe.Current();
		if (probe)
			probe.NativeDecision(this, false);
	}
}
