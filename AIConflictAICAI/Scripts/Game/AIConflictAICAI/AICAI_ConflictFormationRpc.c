enum AICAI_ConflictFormationReplyStage
{
	Rejected,
	Accepted,
	Succeeded,
	Failed,
	Cancelled
}

class AICAI_ConflictFormationIntent : Managed
{
	int RequestId, Epoch, Slot, Generation, AssignmentRevision;
	RplId GroupId;
	AICAI_FormationShape RequestedShape;
	AICAI_MovementSpeed Pace;

	bool Matches(AICAI_ConflictFormationIntent other)
	{
		return other && RequestId == other.RequestId && Epoch == other.Epoch && Slot == other.Slot
			&& Generation == other.Generation && AssignmentRevision == other.AssignmentRevision && GroupId == other.GroupId
			&& RequestedShape == other.RequestedShape && Pace == other.Pace;
	}
}

class AICAI_ConflictFormationCapability : Managed
{
	int Slot, Epoch, Generation, AssignmentRevision;
	RplId GroupId;
	AICAI_FormationShape CurrentShape;
	AICAI_MovementSpeed Pace;
	int ReceivedAt;
}

// The active match provides the current slot binding, current command and receipt history.
// Installing a provider grants no right to any player or bot.
class AICAI_ConflictFormationRequestHandler : Managed
{
	protected static AICF_MatchController s_Match;
	protected static ref AICAI_ConflictFormationRequestHandler s_Handler;

	static bool Install(AICF_MatchController match, AICAI_ConflictFormationRequestHandler handler)
	{
		if (!Replication.IsServer() || !match || !handler || AICF_MatchController.GetActiveController() != match)
			return false;
		if (s_Match == match && s_Handler && s_Handler != handler)
			return false;
		s_Match = match;
		s_Handler = handler;
		return true;
	}

	static void Uninstall(AICAI_ConflictFormationRequestHandler handler)
	{
		if (Replication.IsServer() && s_Handler == handler)
		{
			s_Match = null;
			s_Handler = null;
		}
	}

	static bool IsCurrentPlayer(SCR_PlayerController player)
	{
		if (!Replication.IsServer() || !GetGame() || !player || player.GetPlayerId() <= 0)
			return false;
		PlayerManager players = GetGame().GetPlayerManager();
		return players && players.GetPlayerController(player.GetPlayerId()) == player;
	}

	static void Receive(SCR_PlayerController player, AICAI_ConflictFormationIntent intent)
	{
		if (!intent || !IsCurrentPlayer(player))
			return;
		if (intent.RequestId <= 0 || intent.Epoch <= 0 || intent.Slot < 0
			|| intent.Slot >= AICF_Stage1Config.GROUP_SLOTS_PER_FACTION || intent.Generation <= 0 || intent.AssignmentRevision < 0
			|| !intent.GroupId.IsValid() || intent.RequestedShape < AICAI_FormationShape.Column || intent.RequestedShape > AICAI_FormationShape.Wedge
			|| (intent.Pace != AICAI_MovementSpeed.Slow && intent.Pace != AICAI_MovementSpeed.Normal))
		{
			player.AICAI_SendConflictFormationReply(intent.RequestId, intent.Slot, AICAI_ConflictFormationReplyStage.Rejected, 0, 0, "INVALID_INTENT");
			return;
		}
		if (!s_Match || !s_Handler || AICF_MatchController.GetActiveController() != s_Match)
		{
			player.AICAI_SendConflictFormationReply(intent.RequestId, intent.Slot, AICAI_ConflictFormationReplyStage.Rejected, 0, 0, "MATCH_UNAVAILABLE");
			return;
		}
		s_Handler.Handle(player, intent);
	}

	static void ReceiveCapabilityQuery(SCR_PlayerController player, int queryId, int slot)
	{
		if (!IsCurrentPlayer(player) || queryId <= 0 || slot < 0 || slot >= AICF_Stage1Config.GROUP_SLOTS_PER_FACTION)
			return;
		AICAI_ConflictFormationCapability capability;
		if (s_Match && s_Handler && AICF_MatchController.GetActiveController() == s_Match)
			capability = s_Handler.Describe(player, slot);
		player.AICAI_SendConflictFormationCapability(queryId, slot, capability);
	}

	// The match must resolve slot/faction state and check its live permit before calling this helper.
	static bool ValidateSlot(SCR_PlayerController player, AICAI_ConflictFormationIntent intent, int epoch,
		SCR_CampaignFaction faction, AICF_GroupSlot slot, out string reason)
	{
		reason = "NOT_AUTHORIZED";
		if (!intent || !IsCurrentPlayer(player) || !faction || SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()) != faction)
			return false;
		reason = "STALE_ASSIGNMENT";
		if (intent.Epoch != epoch || !slot || !slot.IsCombatReady() || slot.GetSlotId() != intent.Slot
			|| slot.GetSpawnGeneration() != intent.Generation || slot.GetStrategicAssignmentRevision() != intent.AssignmentRevision)
			return false;
		SCR_AIGroup group = slot.GetGroup();
		if (!group || group.IsDeleted() || group.GetFaction() != faction || group.GetWorld() != GetGame().GetWorld())
			return false;
		RplComponent replication = RplComponent.Cast(group.FindComponent(RplComponent));
		return replication && replication.IsMaster() && replication.Id() == intent.GroupId;
	}

	// SetPermission is called only by an explicit match grant, separate from request handling.
	static AICAI_OrderIssuer ResolvePermittedIssuer(SCR_PlayerController player, AICAI_OrderController orders,
		SCR_AIGroup group, notnull array<ChimeraCharacter> members)
	{
		if (!IsCurrentPlayer(player) || !orders || !group || group.IsDeleted() || members.IsEmpty())
			return null;
		Faction playerFaction = SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId());
		if (!playerFaction || playerFaction != group.GetFaction())
			return null;
		AICAI_OrderIssuer issuer = orders.RegisterPlayer(player.GetPlayerId());
		if (!issuer)
			return null;
		foreach (ChimeraCharacter bot : members)
		{
			AIAgent agent = AICAI_MovementAdapter.FindAgent(bot);
			if (!agent || agent.GetParentGroup() != group || !orders.CanIssueTo(issuer, bot))
				return null;
		}
		return issuer;
	}

	void Handle(SCR_PlayerController player, AICAI_ConflictFormationIntent intent)
	{
		player.AICAI_SendConflictFormationReply(intent.RequestId, intent.Slot, AICAI_ConflictFormationReplyStage.Rejected, 0, 0, "GROUP_UNAVAILABLE");
	}

	AICAI_ConflictFormationCapability Describe(SCR_PlayerController player, int slot)
	{
		return null;
	}
}

modded class SCR_PlayerController
{
	protected ref ScriptInvoker m_AICAI_ConflictFormationReplies = new ScriptInvoker();
	protected ref AICAI_ConflictFormationCapability m_AICAI_ConflictFormationCapability;
	protected bool m_AICAI_ConflictFormationAdvertised;
	protected bool m_AICAI_ConflictFormationMapProbeReady;
	protected int m_AICAI_ConflictFormationSequence, m_AICAI_ConflictFormationQuery;
	protected int m_AICAI_ConflictFormationUiRequest, m_AICAI_ConflictFormationUiSlot, m_AICAI_ConflictFormationUiSentAt;
	protected bool m_AICAI_ConflictFormationUiAck, m_AICAI_ConflictFormationUiTerminal;
	protected string m_AICAI_ConflictFormationUiResult;

	ScriptInvoker AICAI_GetConflictFormationReplies()
	{
		return m_AICAI_ConflictFormationReplies;
	}

	void AICAI_AdvertiseConflictFormation(bool available)
	{
		if (AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(this))
			Rpc(RpcDo_AICAI_ConflictFormationAdvertisement, available);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AICAI_ConflictFormationAdvertisement(bool available)
	{
		m_AICAI_ConflictFormationAdvertised = available;
		if (!available)
		{
			m_AICAI_ConflictFormationCapability = null;
			m_AICAI_ConflictFormationUiRequest = 0;
			m_AICAI_ConflictFormationUiAck = false;
			m_AICAI_ConflictFormationUiTerminal = false;
			m_AICAI_ConflictFormationUiResult = string.Empty;
		}
	}

	bool AICAI_HasConflictFormationAdvertisement()
	{
		return m_AICAI_ConflictFormationAdvertised;
	}

	void AICAI_QueryConflictFormationCapability(int slot)
	{
		if (!m_AICAI_ConflictFormationAdvertised || GetGame().GetPlayerController() != this || m_AICAI_ConflictFormationQuery == int.MAX)
			return;
		Rpc(RpcAsk_AICAI_ConflictFormationCapability, ++m_AICAI_ConflictFormationQuery, slot);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AICAI_ConflictFormationCapability(int query, int slot)
	{
		string mapProbe;
		if (query > 0 && slot == 0 && AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(this)
			&& System.GetCLIParam("aicfOwnFormationProbeWaitForMap", mapProbe) && mapProbe == "on")
			m_AICAI_ConflictFormationMapProbeReady = true;
		AICAI_ConflictFormationRequestHandler.ReceiveCapabilityQuery(this, query, slot);
	}

	bool AICAI_ConflictFormationMapProbeReady()
	{
		return m_AICAI_ConflictFormationMapProbeReady;
	}

	void AICAI_SendConflictFormationCapability(int query, int slot, AICAI_ConflictFormationCapability capability)
	{
		if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(this))
			return;
		if (!capability)
		{
			Rpc(RpcDo_AICAI_ConflictFormationCapability, query, slot, 0, 0, 0, RplId.Invalid(), AICAI_FormationShape.Column, AICAI_MovementSpeed.Normal);
			return;
		}
		Rpc(RpcDo_AICAI_ConflictFormationCapability, query, slot, capability.Epoch, capability.Generation, capability.AssignmentRevision,
			capability.GroupId, capability.CurrentShape, capability.Pace);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AICAI_ConflictFormationCapability(int query, int slot, int epoch, int generation, int revision, RplId group,
		AICAI_FormationShape shape, AICAI_MovementSpeed pace)
	{
		if (!m_AICAI_ConflictFormationAdvertised || query != m_AICAI_ConflictFormationQuery)
			return;
		m_AICAI_ConflictFormationCapability = null;
		if (epoch <= 0 || generation <= 0 || !group.IsValid())
			return;
		AICAI_ConflictFormationCapability capability = new AICAI_ConflictFormationCapability();
		capability.Slot = slot;
		capability.Epoch = epoch;
		capability.Generation = generation;
		capability.AssignmentRevision = revision;
		capability.GroupId = group;
		capability.CurrentShape = shape;
		capability.Pace = pace;
		capability.ReceivedAt = System.GetTickCount();
		m_AICAI_ConflictFormationCapability = capability;
	}

	AICAI_ConflictFormationCapability AICAI_ReadConflictFormationCapability(int slot)
	{
		AICAI_ConflictFormationCapability capability = m_AICAI_ConflictFormationCapability;
		if (!m_AICAI_ConflictFormationAdvertised || !capability || capability.Slot != slot || System.GetTickCount() - capability.ReceivedAt > 2500)
			return null;
		return capability;
	}

	bool AICAI_IsConflictFormationUiPending()
	{
		return m_AICAI_ConflictFormationUiRequest > 0 && !m_AICAI_ConflictFormationUiTerminal
			&& (m_AICAI_ConflictFormationUiAck || System.GetTickCount() - m_AICAI_ConflictFormationUiSentAt < 8000);
	}

	bool AICAI_SubmitConflictFormationUi(int slot, AICAI_FormationShape shape, AICAI_MovementSpeed pace)
	{
		AICAI_ConflictFormationCapability capability = AICAI_ReadConflictFormationCapability(slot);
		if (!capability || AICAI_IsConflictFormationUiPending() || m_AICAI_ConflictFormationSequence == int.MAX || GetGame().GetPlayerController() != this)
			return false;
		m_AICAI_ConflictFormationUiRequest = ++m_AICAI_ConflictFormationSequence;
		m_AICAI_ConflictFormationUiSlot = slot;
		m_AICAI_ConflictFormationUiSentAt = System.GetTickCount();
		m_AICAI_ConflictFormationUiAck = false;
		m_AICAI_ConflictFormationUiTerminal = false;
		m_AICAI_ConflictFormationUiResult = string.Empty;
		AICAI_RequestConflictFormation(m_AICAI_ConflictFormationUiRequest, capability.Epoch, slot, capability.Generation,
			capability.AssignmentRevision, capability.GroupId, shape, pace);
		return true;
	}

	string AICAI_ReadConflictFormationUiResult(int slot)
	{
		if (m_AICAI_ConflictFormationUiRequest <= 0 || slot != m_AICAI_ConflictFormationUiSlot)
			return string.Empty;
		if (!m_AICAI_ConflictFormationUiTerminal && !AICAI_IsConflictFormationUiPending())
			return "Нет ответа сервера";
		return m_AICAI_ConflictFormationUiResult;
	}

	void AICAI_RequestConflictFormation(int requestId, int epoch, int slot, int generation, int assignmentRevision, RplId group,
		AICAI_FormationShape shape, AICAI_MovementSpeed pace)
	{
		if (GetGame().GetPlayerController() != this)
			return;
		Rpc(RpcAsk_AICAI_ConflictFormation, requestId, epoch, slot, generation, assignmentRevision, group, shape, pace);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AICAI_ConflictFormation(int requestId, int epoch, int slot, int generation, int assignmentRevision, RplId group,
		AICAI_FormationShape shape, AICAI_MovementSpeed pace)
	{
		AICAI_ConflictFormationIntent intent = new AICAI_ConflictFormationIntent();
		intent.RequestId = requestId;
		intent.Epoch = epoch;
		intent.Slot = slot;
		intent.Generation = generation;
		intent.AssignmentRevision = assignmentRevision;
		intent.GroupId = group;
		intent.RequestedShape = shape;
		intent.Pace = pace;
		AICAI_ConflictFormationRequestHandler.Receive(this, intent);
	}

	void AICAI_SendConflictFormationReply(int requestId, int slot, AICAI_ConflictFormationReplyStage stage, int orderId, float deadline, string reason)
	{
		if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(this))
			return;
		Rpc(RpcDo_AICAI_ConflictFormationReply, requestId, slot, stage, orderId, deadline, reason);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_AICAI_ConflictFormationReply(int requestId, int slot, AICAI_ConflictFormationReplyStage stage, int orderId, float deadline, string reason)
	{
		if (requestId == m_AICAI_ConflictFormationUiRequest && slot == m_AICAI_ConflictFormationUiSlot && !m_AICAI_ConflictFormationUiTerminal)
		{
			if (stage == AICAI_ConflictFormationReplyStage.Accepted)
			{
				m_AICAI_ConflictFormationUiAck = true;
				m_AICAI_ConflictFormationUiResult = "Принято";
			}
			else
			{
				m_AICAI_ConflictFormationUiTerminal = true;
				if (stage == AICAI_ConflictFormationReplyStage.Succeeded)
					m_AICAI_ConflictFormationUiResult = "Принято · Выполнено";
				else if (m_AICAI_ConflictFormationUiAck)
					m_AICAI_ConflictFormationUiResult = "Принято · " + reason;
				else
					m_AICAI_ConflictFormationUiResult = "Отказ · " + reason;
			}
		}
		m_AICAI_ConflictFormationReplies.Invoke(requestId, slot, stage, orderId, deadline, reason);
	}
}
