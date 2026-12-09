class AICAI_ConflictFaultFoot : AICAI_ConflictFaultProbe
{
	protected ref AICAI_ConflictSlot m_Entry;
	protected ref AICAI_OrderController m_Orders;
	protected ref AICAI_FootRouteAttempt m_Ticket;
	protected ref AICAI_ScenarioGroupLocomotion m_OriginalPermit;
	protected ref array<vector> m_Response = {};
	protected ChimeraCharacter m_Bot;
	protected int m_Order, m_NativeSettledAt;
	protected float m_Deadline;

	bool MatchesAssignment(AICAI_ConflictSlot entry)
	{
		if (!entry || !entry.Slot)
			return false;
		SCR_CampaignMilitaryBaseComponent target = entry.Slot.GetTargetBase();
		if (!Scope(entry.Slot, entry.CampaignFaction, target))
			return false;
		SCR_CampaignMilitaryBaseComponent mainBase = entry.CampaignFaction.GetMainBase();
		if (target.IsHQ() || !mainBase || mainBase == target || mainBase.GetFaction() != entry.CampaignFaction || !mainBase.GetSpawnPoint())
			return false;
		Faction owner = target.GetFaction();
		return owner && owner.GetFactionKey() == m_ExpectedFrom && !target.IsBeingCaptured()
			&& target.GetCaptureState() == SCR_EBaseCaptureState.NONE;
	}

	bool Withhold(AICAI_ConflictSlot entry, AICAI_OrderController orders)
	{
		if (m_ArmedAt)
			return !m_Closed && !m_InjectedAt && entry == m_Entry && orders == m_Orders;
		if (!entry || !orders || !entry.Order || !entry.Permit || !entry.Leader || entry.Arrived || !entry.Points || entry.Points.IsEmpty()
			|| !MatchesAssignment(entry) || entry.Objective != entry.Slot.GetTargetBase()
			|| !entry.IsCurrent(entry.Group, entry.Epoch, entry.Generation))
			return false;
		SCR_CampaignMilitaryBaseComponent base = entry.Objective;
		Faction owner = base.GetFaction();
		SCR_CampaignFaction receiver = m_Match.AICAI_FaultFaction(m_ExpectedTo);
		if (!owner || owner.GetFactionKey() != m_ExpectedFrom || !receiver || owner == receiver
			|| base.IsBeingCaptured() || base.GetCaptureState() != SCR_EBaseCaptureState.NONE)
			return false;
		AICAI_OrderSnapshot order;
		AICAI_FootRouteAttempt route = orders.ReadFootRouteAttempt(entry.Order);
		if (!route || route.GetDeadline() != entry.Deadline
			|| orders.Read(orders.ScenarioIssuer(), entry.Order, order) != AICAI_OrderRequestResult.Accepted
			|| !order || order.GetStatus() != AICAI_OrderStatus.Running || order.GetDeadline() != entry.Deadline
			|| !orders.AICAI_FaultOwnsExactReservation(entry.Leader, entry.Order)
			|| !entry.Permit.Allows(entry.Leader, AICAI_MovementAdapter.FindAgent(entry.Leader)))
			return false;
		if (!Arm(entry.Slot, entry.CampaignFaction, base))
			return false;
		m_Bot = entry.Leader;
		m_Entry = entry;
		m_Orders = orders;
		m_Ticket = route;
		m_OriginalPermit = entry.Permit;
		m_Receiver = receiver;
		m_Order = entry.Order;
		m_Deadline = entry.Deadline;
		m_Response.Copy(entry.Points);
		PrintFormat("%1 stage=footWithheld order=%2 goal=%3 attempt=%4 deadline=%5 bot=%6",
			Prefix(), m_Order, route.GetGoalId(), route.GetNumber(), m_Deadline, m_Bot.GetID());
		// Finish this frame's native runtime iteration before delivering the real game event.
		GetGame().GetCallqueue().CallLater(ApplyOwnerChange, 0);
		return true;
	}

	protected void ApplyOwnerChange()
	{
		if (m_Closed)
			return;
		if (!SameGroup() || m_Slot.GetStrategicAssignmentRevision() != m_PreviousRevision || m_Entry.Order != m_Order
			|| m_Entry.Objective != m_Base || m_Base.GetFaction() != m_PreviousOwner || m_Base.IsBeingCaptured()
			|| !m_Bot || m_Bot.IsDeleted() || m_Bot.GetWorld().GetWorldTime() >= m_Deadline
			|| m_Orders.ReadFootRouteAttempt(m_Order) != m_Ticket || !m_Orders.AICAI_FaultOwnsExactReservation(m_Bot, m_Order))
		{
			Finish(false, "FOOT_IDENTITY_CHANGED_BEFORE_FAULT");
			return;
		}
		m_InjectedAt = System.GetTickCount();
		m_Base.SetFaction(m_Receiver);
		PrintFormat("%1 stage=ownerApplied old=%2 new=%3 observed=%4 at=%5",
			Prefix(), m_ExpectedFrom, m_ExpectedTo, m_Base.GetFaction() == m_Receiver, m_InjectedAt);
		if (m_Base.GetFaction() != m_Receiver)
			Finish(false, "NATIVE_SET_FACTION_REJECTED");
	}

	override protected void CheckResult(int now)
	{
		if (!m_InjectedAt)
			return;
		if (m_Base.GetFaction() != m_Receiver || m_OwnerEvents > 1 || m_StrategicDecisions + m_NativeReplacements > 1)
		{
			Finish(false, "OWNER_OR_DECISION_CHANGED_AGAIN");
			return;
		}
		if (m_ReplayedAt)
		{
			if (m_Orders.AICAI_FaultOwnsExactReservation(m_Bot, m_Order)
				|| m_OriginalPermit.Allows(m_Bot, AICAI_MovementAdapter.FindAgent(m_Bot)))
			{
				Finish(false, "FOOT_REPLAY_AFFECTED_CURRENT_ASSIGNMENT");
				return;
			}
			if (m_NextRevision <= m_PreviousRevision || !m_NewWaypointSeen || m_Match.AICAI_GraphRevision() <= m_PreviousGraph)
				return;
			if (m_Slot.GetStrategicAssignmentRevision() != m_NextRevision)
			{
				Finish(false, "FOOT_REPLAY_AFFECTED_CURRENT_ASSIGNMENT");
				return;
			}
			if (!m_NativeSettledAt)
			{
				if (!RejectLateRoute("current_assignment"))
				{
					Finish(false, "FOOT_OLD_ROUTE_REOPENED_AFTER_DECISION");
					return;
				}
				m_NativeSettledAt = now;
			}
			if (now - m_NativeSettledAt >= QUIET_MS)
				Finish(true, "OWNER_FOOT_REVOKED");
			return;
		}
		if (m_OwnerEvents != 1)
			return;
		AICAI_OrderSnapshot terminal;
		if (m_Orders.Read(m_Orders.ScenarioIssuer(), m_Order, terminal) != AICAI_OrderRequestResult.Accepted
			|| !terminal || terminal.GetStatus() != AICAI_OrderStatus.Cancelled || terminal.GetDeadline() != m_Deadline)
		{
			Finish(false, "FOOT_OLD_ORDER_NOT_CANCELLED");
			return;
		}
		bool reservation = m_Orders.AICAI_FaultOwnsExactReservation(m_Bot, m_Order);
		bool permit = m_OriginalPermit.Allows(m_Bot, AICAI_MovementAdapter.FindAgent(m_Bot));
		PrintFormat("%1 stage=footLate oldOrder=%2 deadline=%3 status=%4 terminalReason=%5 reservation=%6 permit=%7",
			Prefix(), m_Order, terminal.GetDeadline(), terminal.GetStatus(), terminal.GetReason(), reservation, permit);
		if (reservation || permit || !RejectLateRoute("owner_revoked"))
		{
			Finish(false, "FOOT_OLD_ROUTE_OR_AUTHORITY_SURVIVED");
			return;
		}
		m_ReplayedAt = now;
	}

	protected bool RejectLateRoute(string checkpoint)
	{
		bool ticketSurvived = m_Orders.ReadFootRouteAttempt(m_Order) != null;
		bool accepted = m_Orders.CompleteFootRoute(m_Order, m_Ticket, m_Response);
		bool rejected = m_Orders.RejectFootRoute(m_Order, m_Ticket);
		PrintFormat("%1 stage=footReplay checkpoint=%2 ticketSurvived=%3 lateCompleteAccepted=%4 lateRejectAccepted=%5",
			Prefix(), checkpoint, ticketSurvived, accepted, rejected);
		return !ticketSurvived && !accepted && !rejected;
	}

	override protected void DropEvidenceReferences()
	{
		GetGame().GetCallqueue().Remove(ApplyOwnerChange);
		m_Entry = null;
		m_Orders = null;
		m_Ticket = null;
		m_OriginalPermit = null;
		m_Response.Clear();
	}
}

modded class AICAI_ConflictRuntime
{
	int AICAI_FaultEpoch()
	{
		return m_Epoch;
	}

	override protected void TryAcquire(AICAI_ConflictSlot entry)
	{
		string testCase, side;
		if (System.GetCLIParam("aicfOwnFault", testCase) && testCase == "owner-foot"
			&& System.GetCLIParam("aicfOwnFaultSide", side) && side == entry.CampaignFaction.GetFactionKey() && entry.Slot.GetSlotId() == 0)
		{
			AICAI_ConflictFaultFoot probe = AICAI_ConflictFaultFoot.Cast(AICAI_ConflictFaultProbe.Current());
			if (!probe || !probe.MatchesAssignment(entry))
				return;
		}
		super.TryAcquire(entry);
	}

	override protected void ReadMove(AICAI_ConflictSlot entry)
	{
		AICAI_ConflictFaultFoot probe = AICAI_ConflictFaultFoot.Cast(AICAI_ConflictFaultProbe.Current());
		if (probe && probe.Withhold(entry, m_Orders))
			return;
		super.ReadMove(entry);
	}
}

modded class AICAI_OrderController
{
	bool AICAI_FaultOwnsExactReservation(ChimeraCharacter actor, int order)
	{
		AICAI_OrderBinding binding = OwnBinding(actor);
		return order > 0 && binding && (binding.ActiveOrderId == order || binding.BackgroundOrderId == order);
	}
}
