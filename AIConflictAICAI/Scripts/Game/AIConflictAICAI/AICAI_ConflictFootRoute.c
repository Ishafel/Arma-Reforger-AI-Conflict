class AICAI_ConflictFootRouteNode : Managed
{
	vector Position;
	float Distance = float.MAX;
	int Column;
	int Row;
	int Previous = -1;
	bool Closed;
}

// Short, synchronous fallback for a native assignment whose current waypoint
// has no usable path snapshot. The supplied infantry component owns the mesh.
class AICAI_ConflictFootRoute : AICAI_FootRoute
{
	protected static const float MAX_ROUTE = 60;
	protected static const float GRID_STEP = 3;
	protected static const int SIDE_ROWS = 4;
	protected static const int BACK_COLUMNS = 2;
	protected static const int MAX_QUERIES = 160;
	protected static const int MAX_EXPANSIONS = 24;
	protected static const int MAX_MILLISECONDS = 7;

	protected AIPathfindingComponent m_Pathfinding;
	protected BaseWorld m_World;
	protected ref TraceSphere m_Clearance;
	protected ref array<ref AICAI_ConflictFootRouteNode> m_Nodes = {};
	protected ref map<int, int> m_Cells = new map<int, int>();
	protected vector m_Origin, m_Target, m_Facing, m_Side, m_Goal;
	protected float m_HorizontalDistance, m_Arrival;
	protected bool m_HasGoal;
	protected int m_StartedAt, m_Queries;

	// The caller can retain its native task until an entire route is available.
	// On failure result retains its previous contents.
	static bool Build(ChimeraCharacter actor, AIPathfindingComponent pathfinding, vector target, array<vector> result, float arrival = 3)
	{
		if (!Replication.IsServer() || !actor || actor.IsDeleted() || actor.IsInVehicle()
			|| !pathfinding || !pathfinding.GetNavmeshComponent() || !result || !AICAI_MovementRequest.IsFinitePosition(target)
			|| !(arrival > POINT_TOLERANCE && arrival <= 3))
			return false;
		AICAI_ConflictFootRoute search = new AICAI_ConflictFootRoute();
		search.m_Arrival = arrival;
		return search.Find(actor, pathfinding, target, result);
	}

	protected bool Find(ChimeraCharacter actor, AIPathfindingComponent pathfinding, vector target, array<vector> result)
	{
		return InitializeSearch(actor, pathfinding, target) && Search(result);
	}

	protected bool InitializeSearch(ChimeraCharacter actor, AIPathfindingComponent pathfinding, vector target)
	{
		m_World = actor.GetWorld();
		m_Origin = actor.GetOrigin();
		if (!m_World || !AICAI_MovementRequest.IsFinitePosition(m_Origin))
			return false;
		m_HorizontalDistance = vector.DistanceXZ(m_Origin, target);
		if (m_HorizontalDistance > MAX_ROUTE)
			return false;

		m_Target = target;
		m_Pathfinding = pathfinding;
		m_Clearance = CreateClearanceTrace(actor);
		m_StartedAt = System.GetTickCount();
		m_Facing = target - m_Origin;
		m_Facing[1] = 0;
		if (m_HorizontalDistance <= POINT_TOLERANCE)
			m_Facing = "1 0 0";
		else
			m_Facing.Normalize();
		m_Side = Vector(-m_Facing[2], 0, m_Facing[0]);

		vector start;
		if (!Project(m_Origin, "1.1 1.25 1.1", start) || vector.Distance(m_Origin, start) > 1.25)
			return false;
		float entryDistance = vector.Distance(m_Origin, start);
		if (entryDistance > POINT_TOLERANCE && (!TakeQuery() || !SegmentClear(m_World, m_Clearance, m_Origin, start)))
			return false;
		vector goalExtents = Vector(m_Arrival, Math.Min(1.6, m_Arrival), m_Arrival);
		m_HasGoal = Project(target, goalExtents, m_Goal) && vector.Distance(target, m_Goal) <= m_Arrival;

		AICAI_ConflictFootRouteNode root = new AICAI_ConflictFootRouteNode();
		root.Position = start;
		root.Distance = entryDistance;
		m_Nodes.Insert(root);
		m_Cells.Set(CellKey(0, 0), 0);
		return true;
	}

	protected bool HasBudget()
	{
		return m_Queries < MAX_QUERIES && System.GetTickCount(m_StartedAt) < MAX_MILLISECONDS;
	}

	protected bool TakeQuery()
	{
		if (!HasBudget())
			return false;
		m_Queries++;
		return true;
	}

	protected bool Project(vector position, vector extents, out vector projected)
	{
		return TakeQuery() && m_Pathfinding.GetClosestPositionOnNavmesh(position, extents, projected)
			&& AICAI_MovementRequest.IsFinitePosition(projected);
	}

	protected bool CanWalk(vector from, vector to)
	{
		vector hit;
		return TakeQuery() && m_Pathfinding.RayTrace(from, to, hit) && TakeQuery()
			&& SegmentClear(m_World, m_Clearance, from, to);
	}

	protected int CellKey(int column, int row)
	{
		return (column + BACK_COLUMNS) * (2 * SIDE_ROWS + 1) + row + SIDE_ROWS;
	}

	protected int Cell(int column, int row, float height)
	{
		int key = CellKey(column, row);
		int existing;
		if (m_Cells.Find(key, existing))
			return existing;
		// Each unsuccessful projection also lasts only for this search.
		vector sample = m_Origin + m_Facing * (column * GRID_STEP) + m_Side * (row * GRID_STEP);
		sample[1] = height;
		vector position;
		if (!Project(sample, "0.85 1.6 0.85", position) || vector.DistanceXZ(sample, position) > 0.85)
		{
			m_Cells.Set(key, -1);
			return -1;
		}
		AICAI_ConflictFootRouteNode entry = new AICAI_ConflictFootRouteNode();
		entry.Position = position;
		entry.Column = column;
		entry.Row = row;
		existing = m_Nodes.Insert(entry);
		m_Cells.Set(key, existing);
		return existing;
	}

	protected float DistanceToArrival(vector position)
	{
		return Math.Max(0, vector.Distance(position, m_Target) - m_Arrival);
	}

	protected int BestOpen()
	{
		int bestIndex = -1;
		float bestScore = float.MAX;
		foreach (int index, AICAI_ConflictFootRouteNode entry : m_Nodes)
		{
			if (entry.Closed || entry.Distance == float.MAX)
				continue;
			float score = entry.Distance + DistanceToArrival(entry.Position);
			if (score < bestScore)
			{
				bestScore = score;
				bestIndex = index;
			}
		}
		return bestIndex;
	}

	protected bool Search(array<vector> result)
	{
		for (int pass = 0; pass < MAX_EXPANSIONS && HasBudget(); pass++)
		{
			int index = BestOpen();
			if (index < 0)
				return false;
			AICAI_ConflictFootRouteNode entry = m_Nodes[index];
			entry.Closed = true;
			if (vector.Distance(entry.Position, m_Target) <= m_Arrival)
				return Publish(index, false, result);
			if (m_HasGoal && entry.Distance + vector.Distance(entry.Position, m_Goal) <= MAX_ROUTE
				&& CanWalk(entry.Position, m_Goal))
				return Publish(index, true, result);
			// Try forward cells first for deterministic tie breaking.
			for (int advance = 1; advance >= -1 && HasBudget(); advance--)
			{
				for (int side = -1; side <= 1 && HasBudget(); side++)
				{
					if (advance != 0 || side != 0)
						Consider(index, entry.Column + advance, entry.Row + side);
				}
			}
		}
		return false;
	}

	protected void Consider(int from, int column, int row)
	{
		if (column < -BACK_COLUMNS || column * GRID_STEP > m_HorizontalDistance + BACK_COLUMNS * GRID_STEP
			|| row < -SIDE_ROWS || row > SIDE_ROWS)
			return;
		AICAI_ConflictFootRouteNode current = m_Nodes[from];
		int index = Cell(column, row, current.Position[1]);
		if (index < 0)
			return;
		AICAI_ConflictFootRouteNode next = m_Nodes[index];
		if (next.Closed)
			return;
		float move = vector.Distance(current.Position, next.Position);
		float distance = current.Distance + move;
		if (move <= POINT_TOLERANCE || distance >= next.Distance || distance + DistanceToArrival(next.Position) > MAX_ROUTE
			|| !CanWalk(current.Position, next.Position))
			return;
		next.Distance = distance;
		next.Previous = from;
	}

	protected bool Publish(int end, bool appendGoal, array<vector> result)
	{
		array<vector> reversed = {};
		for (int index = end; index >= 0; index = m_Nodes[index].Previous)
			reversed.Insert(m_Nodes[index].Position);
		array<vector> complete = {};
		for (int next = reversed.Count() - 1; next >= 0; next--)
		{
			vector position = reversed[next];
			if (next != reversed.Count() - 1 || vector.Distance(position, m_Origin) > POINT_TOLERANCE)
				complete.Insert(position);
		}
		if (appendGoal)
			complete.Insert(m_Goal);
		if (complete.IsEmpty())
			complete.Insert(m_Nodes[end].Position);
		result.Copy(complete);
		return true;
	}
}
