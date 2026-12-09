enum AICAI_ConflictBoardingSearchResult
{
	Pending,
	Found,
	Failed
}

// Bounded extension of the live navmesh/clearance search, for one exact 009 ticket.
// Each call either resumes the same frontier or finishes it; there is no competing AI task.
class AICAI_ConflictBoardingRouteSearch : AICAI_ConflictFootRoute
{
	protected static const int SLICE_MS = 3;
	protected static const int SEARCH_LIMIT_MS = 1600;
	protected static const int QUERY_LIMIT = 1800;
	protected static const int EXPANSION_LIMIT = 150;
	protected static const int SIDE_LIMIT = 8;
	protected static const int BACK_LIMIT = 3;
	protected static const float LEG_LIMIT = 90;
	protected static const float START_DRIFT_LIMIT = 0.75;
	protected int m_OpenNode = -1, m_Neighbor, m_Expanded;
	protected ChimeraCharacter m_Actor;
	protected ref AICAI_BoardingRoute m_Ticket;

	bool Begin(ChimeraCharacter actor, AIPathfindingComponent pathfinding, AICAI_BoardingRoute ticket, float arrival)
	{
		if (!Replication.IsServer() || !actor || actor.IsDeleted() || actor.IsInVehicle() || !pathfinding || !pathfinding.GetNavmeshComponent()
			|| !ticket || !ticket.GetAttempt() || !AICAI_MovementRequest.IsFinitePosition(ticket.GetTarget())
			|| vector.Distance(actor.GetOrigin(), ticket.GetAttempt().GetStart()) > START_DRIFT_LIMIT)
			return false;
		m_Actor = actor;
		m_Ticket = ticket;
		m_Arrival = arrival;
		return InitializeSearch(actor, pathfinding, ticket.GetTarget());
	}

	bool IsTicket(AICAI_BoardingRoute ticket) { return ticket == m_Ticket; }
	int QueryCount() { return m_Queries; }
	int ExpansionCount() { return m_Expanded; }

	override protected bool HasBudget()
	{
		return m_Queries < QUERY_LIMIT && System.GetTickCount(m_StartedAt) < SEARCH_LIMIT_MS;
	}

	AICAI_ConflictBoardingSearchResult Advance(array<vector> points)
	{
		if (!m_Actor || m_Actor.IsDeleted() || m_Actor.IsInVehicle() || m_Actor.GetWorld() != m_World
			|| m_World.GetWorldTime() >= m_Ticket.GetAttempt().GetDeadline() || vector.Distance(m_Actor.GetOrigin(), m_Origin) > START_DRIFT_LIMIT)
			return AICAI_ConflictBoardingSearchResult.Failed;
		int sliceStart = System.GetTickCount();
		while (HasBudget() && m_Expanded < EXPANSION_LIMIT && System.GetTickCount(sliceStart) < SLICE_MS)
		{
			if (m_OpenNode < 0)
			{
				m_OpenNode = BestOpen();
				if (m_OpenNode < 0)
					return AICAI_ConflictBoardingSearchResult.Failed;
				AICAI_ConflictFootRouteNode entry = m_Nodes[m_OpenNode];
				entry.Closed = true;
				m_Neighbor = 0;
				if (vector.Distance(entry.Position, m_Target) <= m_Arrival)
				{
					Publish(m_OpenNode, false, points);
					return AICAI_ConflictBoardingSearchResult.Found;
				}
				if (m_HasGoal && entry.Distance + vector.Distance(entry.Position, m_Goal) <= LEG_LIMIT && CanWalk(entry.Position, m_Goal))
				{
					Publish(m_OpenNode, true, points);
					return AICAI_ConflictBoardingSearchResult.Found;
				}
			}
			AICAI_ConflictFootRouteNode current = m_Nodes[m_OpenNode];
			int forward = 1 - m_Neighbor / 3;
			int side = m_Neighbor % 3 - 1;
			if (forward || side)
				Consider(m_OpenNode, current.Column + forward, current.Row + side);
			m_Neighbor++;
			if (m_Neighbor == 9)
			{
				m_OpenNode = -1;
				m_Expanded++;
			}
		}
		if (!HasBudget() || m_Expanded >= EXPANSION_LIMIT)
			return AICAI_ConflictBoardingSearchResult.Failed;
		return AICAI_ConflictBoardingSearchResult.Pending;
	}

	override protected void Consider(int from, int column, int row)
	{
		if (column < -BACK_LIMIT || column * GRID_STEP > m_HorizontalDistance + BACK_LIMIT * GRID_STEP || row < -SIDE_LIMIT || row > SIDE_LIMIT)
			return;
		AICAI_ConflictFootRouteNode current = m_Nodes[from];
		int index = Cell(column, row, current.Position[1]);
		if (index < 0)
			return;
		AICAI_ConflictFootRouteNode next = m_Nodes[index];
		if (next.Closed)
			return;
		float step = vector.Distance(current.Position, next.Position);
		float distance = current.Distance + step;
		if (step <= POINT_TOLERANCE || distance >= next.Distance || distance + DistanceToArrival(next.Position) > LEG_LIMIT
			|| !CanWalk(current.Position, next.Position))
			return;
		next.Distance = distance;
		next.Previous = from;
	}
}

modded class AICAI_ConflictBoardingBridge
{
	protected ref AICAI_ConflictBoardingRouteSearch m_AICAI_LongApproach;

	override protected void Deliver(AICAI_ConflictBoardingMember member, AICAI_BoardingSnapshot state)
	{
		string enabled;
		if (!System.GetCLIParam("aicfOwnBoardingLongRoute", enabled) || enabled != "on")
		{
			super.Deliver(member, state);
			return;
		}
		AICAI_BoardingRoute route = member.Controller.ReadRoute(member.LastOrder);
		if (!route || !route.GetAttempt())
		{
			m_AICAI_LongApproach = null;
			return;
		}
		AICAI_FootRouteAttempt attempt = route.GetAttempt();
		if (attempt.GetDeadline() != m_Deadline || route.GetOrderId() != member.LastOrder)
		{
			m_AICAI_LongApproach = null;
			member.Controller.Reject(route);
			return;
		}
		if (!state || state.GetPhase() != AICAI_BoardingPhase.ToWaitingPoint || vector.DistanceXZ(attempt.GetStart(), attempt.GetDestination()) <= 12)
		{
			m_AICAI_LongApproach = null;
			super.Deliver(member, state);
			return;
		}
		array<vector> points = {};
		if (!m_AICAI_LongApproach || !m_AICAI_LongApproach.IsTicket(route))
		{
			m_AICAI_LongApproach = null;
			points.Insert(attempt.GetDestination());
			vector hit;
			if (member.Pathfinding.RayTrace(attempt.GetStart(), attempt.GetDestination(), hit) && member.Controller.Complete(route, points))
			{
				AICAI_ReportLongBoardingRoute(member, route, "DIRECT", true, 1, 0, points.Count());
				return;
			}
			if (!Current() || Expired() || member.Controller.ReadRoute(member.LastOrder) != route)
				return;
			points.Clear();
			AICAI_ConflictBoardingRouteSearch search = new AICAI_ConflictBoardingRouteSearch();
			if (!search.Begin(member.Actor, member.Pathfinding, route, 0.65))
			{
				member.Controller.Reject(route);
				AICAI_ReportLongBoardingRoute(member, route, "INIT_FAILED", false, search.QueryCount(), 0, 0);
				return;
			}
			m_AICAI_LongApproach = search;
		}
		AICAI_ConflictBoardingSearchResult result = m_AICAI_LongApproach.Advance(points);
		if (result == AICAI_ConflictBoardingSearchResult.Pending)
			return;
		int queries = m_AICAI_LongApproach.QueryCount();
		int expanded = m_AICAI_LongApproach.ExpansionCount();
		m_AICAI_LongApproach = null;
		bool delivered = result == AICAI_ConflictBoardingSearchResult.Found && Current() && !Expired()
			&& member.Controller.ReadRoute(member.LastOrder) == route && member.Controller.Complete(route, points);
		if (!delivered)
			member.Controller.Reject(route);
		AICAI_ReportLongBoardingRoute(member, route, typename.EnumToString(AICAI_ConflictBoardingSearchResult, result), delivered, queries, expanded, points.Count());
	}

	protected void AICAI_ReportLongBoardingRoute(AICAI_ConflictBoardingMember member, AICAI_BoardingRoute route,
		string reason, bool delivered, int queries, int expanded, int count)
	{
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_LONG_ROUTE position=%2 child=%3 attempt=%4 result=%5 delivered=%6 queries=%7 expanded=%8 points=%9",
			m_Operation, member.Position, route.GetChildOrder(), route.GetAttempt().GetNumber(), reason, delivered, queries, expanded, count);
	}

	override void Close(string reason)
	{
		m_AICAI_LongApproach = null;
		super.Close(reason);
	}
}
