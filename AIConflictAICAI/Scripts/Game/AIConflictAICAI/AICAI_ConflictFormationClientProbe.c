// Optional fixture entry. Invoke only after the server resolves the exact selected slot.
// It sends a test ticket to an existing Steam player and never grants rights or changes faction.
class AICAI_ConflictFormationClientProbe : Managed
{
	protected static ref AICAI_ConflictFormationClientProbe s_Test;
	protected SCR_PlayerController m_Player;
	protected string m_Case, m_Run;
	protected int m_Request, m_Epoch, m_Slot, m_Generation, m_Revision, m_Order, m_Acks;
	protected RplId m_Group;
	protected float m_Deadline;
	protected bool m_DuplicateSent, m_TerminalSeen, m_Finished;

	static bool CaseMatches(string testCase)
	{
		string configured;
		return (testCase == "authorized" || testCase == "no-right" || testCase == "wrong-faction")
			&& System.GetCLIParam("aicaiConflictFormationProbe", configured) && configured == testCase;
	}

	static bool Stage(SCR_PlayerController player, AICF_GroupSlot slot, int epoch, int request)
	{
		string testCase;
		if (RplSession.Mode() != RplMode.Dedicated || !System.GetCLIParam("aicaiConflictFormationProbe", testCase)
			|| !CaseMatches(testCase) || !AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player) || !slot || !slot.IsCombatReady()
			|| epoch <= 0 || request <= 0 || !slot.GetGroup())
			return false;
		SCR_AIGroup group = slot.GetGroup();
		RplComponent replication = RplComponent.Cast(group.FindComponent(RplComponent));
		Faction playerFaction = SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId());
		bool sameFaction = playerFaction && playerFaction == group.GetFaction();
		if (!playerFaction || !replication || !replication.IsMaster() || !replication.Id().IsValid()
			|| (testCase == "wrong-faction" && sameFaction) || (testCase != "wrong-faction" && !sameFaction))
			return false;
		PrintFormat("AICAI_CONFLICT_FORMATION_PROBE side=server case=%1 player=%2 faction=%3 group=%4 generation=%5 revision=%6 sameFaction=%7",
			testCase, player.GetPlayerId(), playerFaction.GetFactionKey(), replication.Id().AsString(), slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(), sameFaction);
		player.AICAI_SendConflictFormationProbe(testCase, request, epoch, slot.GetSlotId(), slot.GetSpawnGeneration(),
			slot.GetStrategicAssignmentRevision(), replication.Id());
		return true;
	}

	static void Start(SCR_PlayerController player, string testCase, int request, int epoch, int slot, int generation, int revision, RplId group)
	{
		string run;
		if (s_Test || Replication.IsServer() || !player || GetGame().GetPlayerController() != player || !CaseMatches(testCase)
			|| !System.GetCLIParam("aicaiLocoRun", run))
			return;
		s_Test = new AICAI_ConflictFormationClientProbe();
		s_Test.m_Player = player;
		s_Test.m_Case = testCase;
		s_Test.m_Run = run;
		s_Test.m_Request = request;
		s_Test.m_Epoch = epoch;
		s_Test.m_Slot = slot;
		s_Test.m_Generation = generation;
		s_Test.m_Revision = revision;
		s_Test.m_Group = group;
		player.AICAI_GetConflictFormationReplies().Insert(s_Test.OnReply);
		GetGame().GetCallqueue().CallLater(s_Test.Send, 0);
		GetGame().GetCallqueue().CallLater(s_Test.Timeout, 75000);
	}

	protected void Send()
	{
		if (m_Player)
		{
			m_Player.AICAI_RequestConflictFormation(m_Request, m_Epoch, m_Slot, m_Generation, m_Revision, m_Group,
				AICAI_FormationShape.Line, AICAI_MovementSpeed.Slow);
		}
	}

	protected void OnReply(int request, int slot, AICAI_ConflictFormationReplyStage stage, int order, float deadline, string reason)
	{
		if (m_Finished || request != m_Request || slot != m_Slot)
			return;
		PrintFormat("AICAI_CONFLICT_FORMATION_PROBE run=%1 side=client case=%2 stage=%3 request=%4 order=%5 deadline=%6 reason=%7",
			m_Run, m_Case, typename.EnumToString(AICAI_ConflictFormationReplyStage, stage), request, order, deadline, reason);
		if (m_Case != "authorized")
		{
			bool denied = stage == AICAI_ConflictFormationReplyStage.Rejected && reason == "NOT_AUTHORIZED" && !order && deadline == 0;
			Finish(denied, "playerDenied");
			return;
		}
		if (stage == AICAI_ConflictFormationReplyStage.Accepted)
		{
			if (order <= 0 || deadline <= 0 || (m_Acks && (order != m_Order || deadline != m_Deadline)))
			{
				Finish(false, "changedOrderOrDeadline");
				return;
			}
			m_Order = order;
			m_Deadline = deadline;
			m_Acks++;
			if (!m_DuplicateSent)
			{
				m_DuplicateSent = true;
				GetGame().GetCallqueue().CallLater(Send, 0);
			}
			return;
		}
		if (stage != AICAI_ConflictFormationReplyStage.Succeeded || m_Acks == 0 || order != m_Order || deadline != m_Deadline)
		{
			Finish(false, "unexpectedTerminal");
			return;
		}
		if (m_Acks >= 2 || m_TerminalSeen)
		{
			Finish(true, "terminalAndReplay");
			return;
		}
		m_TerminalSeen = true;
		// Ask again after completion if the first duplicate raced the terminal transition.
		GetGame().GetCallqueue().CallLater(Send, 0);
	}

	protected void Timeout()
	{
		Finish(false, "clientTimeout");
	}

	protected void Finish(bool passed, string result)
	{
		if (m_Finished)
			return;
		m_Finished = true;
		GetGame().GetCallqueue().Remove(Send);
		GetGame().GetCallqueue().Remove(Timeout);
		if (m_Player)
			m_Player.AICAI_GetConflictFormationReplies().Remove(OnReply);
		PrintFormat("AICAI_CONFLICT_FORMATION_PROBE run=%1 side=client case=%2 result=%3 passed=%4", m_Run, m_Case, result, passed);
		m_Player = null;
	}
}

modded class SCR_PlayerController
{
	void AICAI_SendConflictFormationProbe(string testCase, int request, int epoch, int slot, int generation, int revision, RplId group)
	{
		if (AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(this) && AICAI_ConflictFormationClientProbe.CaseMatches(testCase))
			Rpc(RpcDo_AICAI_ConflictFormationProbe, testCase, request, epoch, slot, generation, revision, group);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AICAI_ConflictFormationProbe(string testCase, int request, int epoch, int slot, int generation, int revision, RplId group)
	{
		AICAI_ConflictFormationClientProbe.Start(this, testCase, request, epoch, slot, generation, revision, group);
	}
}
