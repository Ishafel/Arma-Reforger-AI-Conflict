class AICAI_ConflictFormationContext : Managed
{
	AICF_GroupSlot Slot;
	SCR_CampaignFaction CampaignFaction;
	AICAI_ConflictFormationBinding Binding;
	int Epoch, Generation, AssignmentRevision, FormationId;

	bool SameGeneration(AICAI_ConflictFormationContext other)
	{
		return other && other.CampaignFaction == CampaignFaction && other.Slot == Slot && other.Binding == Binding
			&& other.Epoch == Epoch && other.Generation == Generation;
	}

	bool SameAssignment(AICAI_ConflictFormationContext other)
	{
		return SameGeneration(other) && other.AssignmentRevision == AssignmentRevision && other.FormationId == FormationId;
	}

	AICAI_ConflictFormationContext Snapshot()
	{
		AICAI_ConflictFormationContext copy = new AICAI_ConflictFormationContext();
		copy.Slot = Slot;
		copy.CampaignFaction = CampaignFaction;
		copy.Binding = Binding;
		copy.Epoch = Epoch;
		copy.Generation = Generation;
		copy.AssignmentRevision = AssignmentRevision;
		copy.FormationId = FormationId;
		return copy;
	}
}

// Returns the current managed, pedestrian formation for the exact faction and slot.
// Resolve and validate the mode's entry, faction state and assignment before returning a context.
class AICAI_ConflictFormationLookup : Managed
{
	AICAI_ConflictFormationContext LookupFormation(SCR_CampaignFaction faction, int slot)
	{
		return null;
	}
}

class AICAI_ConflictFormationReceipt : Managed
{
	ref AICAI_ConflictFormationIntent Intent;
	ref AICAI_ConflictFormationContext Context;
	AICAI_ConflictFormationReplyStage Stage;
	string Reason;
	float Deadline;
	bool HavePosition;
	vector LeaderPosition, MedicPosition;
	float LeaderMotion, MedicMotion;
}

class AICAI_ConflictFormationRecipient : Managed
{
	SCR_PlayerController Player;
	ref AICAI_OrderIssuer Issuer;
	ref AICAI_ConflictFormationContext Grant;
	ref AICAI_ConflictFormationReceipt Pending;
	ref array<ref AICAI_ConflictFormationReceipt> Receipts = {};
	int LastRequest;

	AICAI_ConflictFormationReceipt FindReceipt(int request)
	{
		foreach (AICAI_ConflictFormationReceipt receipt : Receipts)
		{
			if (receipt.Intent.RequestId == request)
				return receipt;
		}
		return null;
	}
}

class AICAI_ConflictFormationProvider : AICAI_ConflictFormationRequestHandler
{
	protected static const int MAX_CLIENTS = 128;
	protected static const int MAX_RECEIPTS = 16;
	protected static const float OBSERVED_MOVE = 0.35;
	protected AICAI_ConflictFormationLookup m_Lookup;
	protected AICF_MatchController m_Match;
	protected SCR_GameModeCampaign m_Campaign;
	protected ref map<int, ref AICAI_ConflictFormationRecipient> m_Recipients = new map<int, ref AICAI_ConflictFormationRecipient>();
	protected bool m_Started;

	void AICAI_ConflictFormationProvider(AICAI_ConflictFormationLookup lookup)
	{
		m_Lookup = lookup;
	}

	bool Start(AICF_MatchController match)
	{
		if (m_Started)
			return IsCurrent() && m_Match == match;
		if (!Replication.IsServer() || !GetGame() || !m_Lookup)
			return false;
		SCR_GameModeCampaign campaign = SCR_GameModeCampaign.Cast(GetGame().GetGameMode());
		if (!campaign || !campaign.IsMaster() || !AICAI_ConflictFormationRequestHandler.Install(match, this))
			return false;
		m_Match = match;
		m_Campaign = campaign;
		m_Started = true;
		m_Campaign.GetOnPlayerRegistered().Insert(OnRegistered);
		m_Campaign.GetOnPlayerDisconnected().Insert(OnDisconnected);
		array<int> players = {};
		GetGame().GetPlayerManager().GetPlayers(players);
		foreach (int playerId : players)
			OnRegistered(playerId);
		return true;
	}

	protected bool IsCurrent()
	{
		return m_Started && Replication.IsServer() && GetGame() && m_Lookup && m_Match && AICF_MatchController.GetActiveController() == m_Match
			&& m_Campaign && m_Campaign.IsMaster() && GetGame().GetGameMode() == m_Campaign;
	}

	protected void OnRegistered(int playerId)
	{
		if (!IsCurrent() || playerId <= 0)
			return;
		SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
		if (AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player))
			player.AICAI_AdvertiseConflictFormation(true);
	}

	protected void OnDisconnected(int playerId, KickCauseCode cause, int timeout)
	{
		AICAI_ConflictFormationRecipient recipient = m_Recipients.Get(playerId);
		if (recipient && !AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(recipient.Player))
		{
			Release(recipient, "PLAYER_DISCONNECTED");
			m_Recipients.Remove(playerId);
		}
	}

	protected AICAI_ConflictFormationRecipient FindRecipient(SCR_PlayerController player, bool create = false)
	{
		if (!IsCurrent() || !AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player))
			return null;
		int playerId = player.GetPlayerId();
		AICAI_ConflictFormationRecipient recipient = m_Recipients.Get(playerId);
		if (recipient && recipient.Player == player)
			return recipient;
		if (!create)
			return null;
		if (recipient)
		{
			Release(recipient, "PLAYER_REPLACED");
			m_Recipients.Remove(playerId);
		}
		if (m_Recipients.Count() >= MAX_CLIENTS)
			return null;
		recipient = new AICAI_ConflictFormationRecipient();
		recipient.Player = player;
		m_Recipients.Set(playerId, recipient);
		return recipient;
	}

	protected AICAI_ConflictFormationContext CurrentContext(SCR_CampaignFaction faction, int slotId)
	{
		if (!IsCurrent() || !faction || !m_Campaign.IsRunning())
			return null;
		AICAI_ConflictFormationContext context = m_Lookup.LookupFormation(faction, slotId);
		if (!context || context.CampaignFaction != faction || !context.Slot || !context.Binding || !context.Binding.IsCurrent() || context.Epoch <= 0
			|| context.Slot.GetSlotId() != slotId || context.Slot.GetSpawnGeneration() != context.Generation
			|| context.Slot.GetStrategicAssignmentRevision() != context.AssignmentRevision || context.FormationId <= 0)
			return null;
		return context;
	}

	// The server calls Grant only after deciding that this exact connected player owns the right.
	bool Grant(SCR_PlayerController player, SCR_CampaignFaction faction, int slotId)
	{
		if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player) || !faction || SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()) != faction)
			return false;
		AICAI_ConflictFormationContext context = CurrentContext(faction, slotId);
		if (!context)
			return false;
		int playerId = player.GetPlayerId();
		AICAI_ConflictFormationRecipient recipient = FindRecipient(player, true);
		if (!recipient)
			return false;
		foreach (int otherId, AICAI_ConflictFormationRecipient other : m_Recipients)
		{
			if (otherId != playerId && other.Grant && other.Grant.SameGeneration(context))
				return false;
		}
		if (recipient.Grant && recipient.Grant.SameGeneration(context) && context.Binding.ResolvePlayer(player) == recipient.Issuer)
			return true;
		if (recipient.Grant)
			Release(recipient, "PERMISSION_REVOKED");
		AICAI_OrderIssuer issuer = context.Binding.AICAI_GrantConflictFormationPlayer(player);
		if (!issuer)
			return false;
		recipient.Grant = context.Snapshot();
		recipient.Issuer = issuer;
		player.AICAI_AdvertiseConflictFormation(true);
		return true;
	}

	bool Revoke(SCR_PlayerController player)
	{
		if (!player)
			return false;
		AICAI_ConflictFormationRecipient recipient = m_Recipients.Get(player.GetPlayerId());
		if (!recipient || recipient.Player != player || !recipient.Grant)
			return false;
		Release(recipient, "PERMISSION_REVOKED");
		return true;
	}

	void Retire(AICAI_ConflictFormationBinding binding, string reason)
	{
		if (!binding)
			return;
		foreach (int id, AICAI_ConflictFormationRecipient recipient : m_Recipients)
		{
			if (recipient.Grant && recipient.Grant.Binding == binding)
				Release(recipient, reason);
		}
	}

	protected void Release(AICAI_ConflictFormationRecipient recipient, string reason)
	{
		if (recipient.Pending)
			Finish(recipient, AICAI_ConflictFormationReplyStage.Cancelled, reason);
		if (recipient.Grant && recipient.Grant.Binding && recipient.Issuer)
			recipient.Grant.Binding.AICAI_RevokeConflictFormationPlayer(recipient.Issuer);
		recipient.Grant = null;
		recipient.Issuer = null;
	}

	protected AICAI_ConflictFormationContext PermittedContext(AICAI_ConflictFormationRecipient recipient, int slot)
	{
		if (!recipient || !recipient.Grant || !recipient.Grant.Slot || !recipient.Player || recipient.Grant.Slot.GetSlotId() != slot
			|| SCR_FactionManager.SGetPlayerFaction(recipient.Player.GetPlayerId()) != recipient.Grant.CampaignFaction)
			return null;
		AICAI_ConflictFormationContext context = CurrentContext(recipient.Grant.CampaignFaction, slot);
		if (!recipient.Grant.SameGeneration(context) || context.Binding.ResolvePlayer(recipient.Player) != recipient.Issuer)
			return null;
		return context;
	}

	override AICAI_ConflictFormationCapability Describe(SCR_PlayerController player, int slot)
	{
		AICAI_ConflictFormationContext context = PermittedContext(FindRecipient(player), slot);
		if (!context)
			return null;
		AICAI_FormationShape shape;
		AICAI_MovementSpeed pace;
		float deadline;
		if (!context.Binding.GetFormation().AICAI_ReadConflictFormationCommand(context.FormationId, shape, pace, deadline))
			return null;
		RplComponent replication = RplComponent.Cast(context.Slot.GetGroup().FindComponent(RplComponent));
		if (!replication || !replication.IsMaster() || !replication.Id().IsValid())
			return null;
		AICAI_ConflictFormationCapability capability = new AICAI_ConflictFormationCapability();
		capability.Slot = slot;
		capability.Epoch = context.Epoch;
		capability.Generation = context.Generation;
		capability.AssignmentRevision = context.AssignmentRevision;
		capability.GroupId = replication.Id();
		capability.CurrentShape = shape;
		capability.Pace = pace;
		return capability;
	}

	override void Handle(SCR_PlayerController player, AICAI_ConflictFormationIntent intent)
	{
		if (!intent)
			return;
		AICAI_ConflictFormationRecipient recipient = FindRecipient(player, true);
		if (!recipient)
		{
			Reject(player, intent, "SESSION_UNAVAILABLE");
			return;
		}
		AICAI_ConflictFormationReceipt existing = recipient.FindReceipt(intent.RequestId);
		if (existing)
		{
			if (!existing.Intent.Matches(intent))
			{
				Reject(player, intent, "COMMAND_CONFLICT");
				return;
			}
			if (existing == recipient.Pending && !existing.Context.SameAssignment(PermittedContext(recipient, intent.Slot)))
			{
				Finish(recipient, AICAI_ConflictFormationReplyStage.Cancelled, "PERMISSION_OR_ASSIGNMENT_CHANGED");
				return;
			}
			Reply(player, existing, true);
			return;
		}
		if (intent.RequestId <= recipient.LastRequest)
		{
			Reject(player, intent, "STALE_REQUEST");
			return;
		}
		AICAI_ConflictFormationContext context = PermittedContext(recipient, intent.Slot);
		if (!context)
		{
			RejectNew(recipient, intent, "NOT_AUTHORIZED");
			return;
		}
		string reason;
		if (!ValidateSlot(player, intent, context.Epoch, context.CampaignFaction, context.Slot, reason))
		{
			RejectNew(recipient, intent, reason);
			return;
		}
		if (recipient.Pending)
		{
			RejectNew(recipient, intent, "REQUEST_PENDING");
			return;
		}
		AICAI_FormationController formation = context.Binding.GetFormation();
		AICAI_FormationShape previousShape;
		AICAI_MovementSpeed previousPace;
		float deadline;
		if (!formation.AICAI_ReadConflictFormationCommand(context.FormationId, previousShape, previousPace, deadline)
			|| !formation.AICAI_ApplyConflictFormation(context.FormationId, context.Binding.GetCommander(), intent.RequestedShape, intent.Pace))
		{
			RejectNew(recipient, intent, "FORMATION_UNAVAILABLE");
			return;
		}
		AICAI_ConflictFormationReceipt receipt = new AICAI_ConflictFormationReceipt();
		receipt.Intent = intent;
		receipt.Context = context.Snapshot();
		receipt.Stage = AICAI_ConflictFormationReplyStage.Accepted;
		receipt.Reason = "ACCEPTED";
		receipt.Deadline = deadline;
		Record(recipient, receipt);
		recipient.Pending = receipt;
		Reply(player, receipt, false);
	}

	protected void Record(AICAI_ConflictFormationRecipient recipient, AICAI_ConflictFormationReceipt receipt)
	{
		if (recipient.Receipts.Count() >= MAX_RECEIPTS)
		{
			foreach (int index, AICAI_ConflictFormationReceipt previous : recipient.Receipts)
			{
				if (previous != recipient.Pending)
				{
					recipient.Receipts.RemoveOrdered(index);
					break;
				}
			}
		}
		recipient.Receipts.Insert(receipt);
		recipient.LastRequest = receipt.Intent.RequestId;
	}

	void Update()
	{
		if (!IsCurrent())
			return;
		array<int> disconnected = {};
		foreach (int id, AICAI_ConflictFormationRecipient recipient : m_Recipients)
		{
			if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(recipient.Player))
			{
				Release(recipient, "PLAYER_DISCONNECTED");
				disconnected.Insert(id);
				continue;
			}
			if (!recipient.Grant)
				continue;
			if (SCR_FactionManager.SGetPlayerFaction(id) != recipient.Grant.CampaignFaction || !recipient.Grant.Binding || !recipient.Grant.Binding.IsCurrent())
			{
				Release(recipient, "PERMISSION_REVOKED");
				continue;
			}
			if (recipient.Pending)
				Poll(recipient);
		}
		foreach (int id : disconnected)
			m_Recipients.Remove(id);
	}

	protected void Poll(AICAI_ConflictFormationRecipient recipient)
	{
		AICAI_ConflictFormationReceipt receipt = recipient.Pending;
		AICAI_ConflictFormationContext expected = receipt.Context;
		AICAI_ConflictFormationContext current = PermittedContext(recipient, receipt.Intent.Slot);
		AICAI_FormationController formation;
		if (expected.Binding)
			formation = expected.Binding.GetFormation();
		AICAI_FormationSnapshot snapshot;
		if (formation)
			snapshot = formation.Read(expected.FormationId);
		if (!snapshot || snapshot.GetDeadline() != receipt.Deadline)
		{
			Finish(recipient, AICAI_ConflictFormationReplyStage.Cancelled, "ASSIGNMENT_CHANGED");
			return;
		}
		AICAI_FormationStatus status = snapshot.GetStatus();
		if (status != AICAI_FormationStatus.Queued && status != AICAI_FormationStatus.Running)
		{
			AICAI_ConflictFormationReplyStage ending = AICAI_ConflictFormationReplyStage.Failed;
			if (status == AICAI_FormationStatus.Cancelled)
				ending = AICAI_ConflictFormationReplyStage.Cancelled;
			string reason = "APPLICATION_NOT_OBSERVED";
			if (status != AICAI_FormationStatus.Succeeded)
				reason = TerminalReason(snapshot);
			Finish(recipient, ending, reason);
			return;
		}
		if (!expected.SameAssignment(current))
		{
			Finish(recipient, AICAI_ConflictFormationReplyStage.Cancelled, "ASSIGNMENT_CHANGED");
			return;
		}
		vector leader, medic;
		if (!formation.AICAI_ReadConflictFormationApplication(expected.FormationId, receipt.Intent.RequestedShape, receipt.Intent.Pace, leader, medic))
		{
			receipt.HavePosition = false;
			return;
		}
		if (receipt.HavePosition)
		{
			receipt.LeaderMotion += vector.DistanceXZ(leader, receipt.LeaderPosition);
			receipt.MedicMotion += vector.DistanceXZ(medic, receipt.MedicPosition);
		}
		receipt.HavePosition = true;
		receipt.LeaderPosition = leader;
		receipt.MedicPosition = medic;
		if (receipt.LeaderMotion >= OBSERVED_MOVE && receipt.MedicMotion >= OBSERVED_MOVE)
		{
			PrintFormat("AICAI_CONFLICT_FORMATION_APPLIED slot=%1 formation=%2 request=%3 shape=%4 pace=%5 leaderM=%6 medicM=%7",
				receipt.Intent.Slot, expected.FormationId, receipt.Intent.RequestId, receipt.Intent.RequestedShape, receipt.Intent.Pace, receipt.LeaderMotion, receipt.MedicMotion);
			Finish(recipient, AICAI_ConflictFormationReplyStage.Succeeded, "APPLIED");
		}
	}

	protected string TerminalReason(AICAI_FormationSnapshot snapshot)
	{
		for (int index = 0; index < snapshot.GetMemberCount(); index++)
		{
			AICAI_FormationMemberSnapshot member = snapshot.GetMember(index);
			if (member && member.GetReason() != AICAI_OrderReason.None)
				return typename.EnumToString(AICAI_OrderReason, member.GetReason());
		}
		return typename.EnumToString(AICAI_FormationStatus, snapshot.GetStatus());
	}

	protected void Finish(AICAI_ConflictFormationRecipient recipient, AICAI_ConflictFormationReplyStage stage, string reason)
	{
		AICAI_ConflictFormationReceipt receipt = recipient.Pending;
		if (!receipt)
			return;
		recipient.Pending = null;
		receipt.Stage = stage;
		receipt.Reason = reason;
		Reply(recipient.Player, receipt, false);
	}

	protected void Reply(SCR_PlayerController player, AICAI_ConflictFormationReceipt receipt, bool replay)
	{
		if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player))
			return;
		int formationId;
		if (receipt.Context)
			formationId = receipt.Context.FormationId;
		player.AICAI_SendConflictFormationReply(receipt.Intent.RequestId, receipt.Intent.Slot, receipt.Stage,
			formationId, receipt.Deadline, receipt.Reason);
		PrintFormat("AICAI_CONFLICT_FORMATION_REPLY player=%1 request=%2 slot=%3 formation=%4 deadline=%5 stage=%6 reason=%7 replay=%8 epoch=%9",
			player.GetPlayerId(), receipt.Intent.RequestId, receipt.Intent.Slot, formationId, receipt.Deadline,
			typename.EnumToString(AICAI_ConflictFormationReplyStage, receipt.Stage), receipt.Reason, replay, receipt.Intent.Epoch);
	}

	protected void RejectNew(AICAI_ConflictFormationRecipient recipient, AICAI_ConflictFormationIntent intent, string reason)
	{
		AICAI_ConflictFormationReceipt receipt = new AICAI_ConflictFormationReceipt();
		receipt.Intent = intent;
		receipt.Stage = AICAI_ConflictFormationReplyStage.Rejected;
		receipt.Reason = reason;
		Record(recipient, receipt);
		Reply(recipient.Player, receipt, false);
	}

	protected void Reject(SCR_PlayerController player, AICAI_ConflictFormationIntent intent, string reason)
	{
		if (!AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player) || !intent)
			return;
		player.AICAI_SendConflictFormationReply(intent.RequestId, intent.Slot, AICAI_ConflictFormationReplyStage.Rejected, 0, 0, reason);
		PrintFormat("AICAI_CONFLICT_FORMATION_REPLY player=%1 request=%2 slot=%3 stage=Rejected reason=%4",
			player.GetPlayerId(), intent.RequestId, intent.Slot, reason);
	}

	void Stop()
	{
		if (!m_Started)
			return;
		AICAI_ConflictFormationRequestHandler.Uninstall(this);
		if (m_Campaign)
		{
			m_Campaign.GetOnPlayerRegistered().Remove(OnRegistered);
			m_Campaign.GetOnPlayerDisconnected().Remove(OnDisconnected);
		}
		foreach (int id, AICAI_ConflictFormationRecipient recipient : m_Recipients)
			Release(recipient, "MATCH_ENDED");
		if (GetGame() && GetGame().GetPlayerManager())
		{
			array<int> players = {};
			GetGame().GetPlayerManager().GetPlayers(players);
			foreach (int playerId : players)
			{
				SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerManager().GetPlayerController(playerId));
				if (AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player))
					player.AICAI_AdvertiseConflictFormation(false);
			}
		}
		m_Recipients.Clear();
		m_Started = false;
		m_Campaign = null;
		m_Match = null;
	}
}

modded class AICAI_ConflictFormationBinding
{
	AICAI_OrderIssuer AICAI_GrantConflictFormationPlayer(SCR_PlayerController player)
	{
		if (!IsCurrent() || !AICAI_ConflictFormationRequestHandler.IsCurrentPlayer(player)
			|| SCR_FactionManager.SGetPlayerFaction(player.GetPlayerId()) != m_Faction)
			return null;
		AICAI_OrderIssuer issuer = m_Orders.RegisterPlayer(player.GetPlayerId());
		if (!issuer)
			return null;
		array<ChimeraCharacter> granted = {};
		foreach (ChimeraCharacter bot : m_Members)
		{
			if (!m_Orders.SetPermission(issuer, bot, true))
			{
				foreach (ChimeraCharacter previous : granted)
					m_Orders.SetPermission(issuer, previous, false);
				return null;
			}
			granted.Insert(bot);
		}
		return issuer;
	}

	void AICAI_RevokeConflictFormationPlayer(AICAI_OrderIssuer issuer)
	{
		if (m_Orders && issuer)
		{
			foreach (ChimeraCharacter bot : m_Members)
				m_Orders.SetPermission(issuer, bot, false);
		}
	}
}

modded class AICAI_FormationController
{
	bool AICAI_ReadConflictFormationCommand(int id, out AICAI_FormationShape shape, out AICAI_MovementSpeed pace, out float deadline)
	{
		if (!OnServer() || !m_Active || m_Active.Id != id || m_Active.Command != AICAI_FormationCommand.Follow || m_Active.Passage
			|| m_Active.Members.Count() != 2 || m_World.GetWorldTime() >= m_Active.Deadline)
			return false;
		shape = m_Active.LayoutShape;
		pace = m_Active.Pace;
		deadline = m_Active.Deadline;
		return true;
	}

	bool AICAI_ApplyConflictFormation(int id, AICAI_OrderIssuer issuer, AICAI_FormationShape shape, AICAI_MovementSpeed pace)
	{
		if (!CanChange(issuer, id) || m_Active.Command != AICAI_FormationCommand.Follow || m_Active.Passage || !ValidShape(shape) || !ValidPace(pace))
			return false;
		if (m_Active.LayoutShape != shape && !SetShape(issuer, id, shape))
			return false;
		return SetPace(issuer, id, pace);
	}

	bool AICAI_ReadConflictFormationApplication(int id, AICAI_FormationShape shape, AICAI_MovementSpeed pace, out vector leader, out vector medic)
	{
		AICAI_FormationShape actualShape;
		AICAI_MovementSpeed actualPace;
		float deadline;
		if (!AICAI_ReadConflictFormationCommand(id, actualShape, actualPace, deadline) || actualShape != shape || actualPace != pace || m_Active.LeaderSlot != 0)
			return false;
		foreach (AICAI_FormationMember member : m_Active.Members)
		{
			vector target;
			AICAI_OrderSnapshot order;
			if (!member.Bot || !member.ChildOrder || member.HasTargetChange || member.AppliedPace != pace || !TryTarget(member, target)
				|| vector.DistanceXZ(member.Target, target) > 0.05 || m_Orders.Read(m_Orders.ScenarioIssuer(), member.ChildOrder, order) != AICAI_OrderRequestResult.Accepted
				|| !order || order.GetStatus() != AICAI_OrderStatus.Running || order.GetDeadline() != deadline)
				return false;
			AICAI_LocomotionAdapter drive = AICAI_MovementController.FindOwnedAdapter(member.Bot);
			if (!drive || !drive.AICAI_UsesConflictFormationPace(pace))
				return false;
			if (member.Slot == 0)
				leader = member.Bot.GetOrigin();
			else if (member.Slot == 1)
				medic = member.Bot.GetOrigin();
			else
				return false;
		}
		return true;
	}
}

modded class AICAI_LocomotionAdapter
{
	bool AICAI_UsesConflictFormationPace(AICAI_MovementSpeed pace)
	{
		return m_ScenarioGroup && m_Pace == pace && m_Command && m_Command.IsCurrent() && m_FootRoute && m_FootRoute.IsReady()
			&& m_OwnedBranch && CanDrive() && m_Controller.HasTimeRemaining();
	}
}
