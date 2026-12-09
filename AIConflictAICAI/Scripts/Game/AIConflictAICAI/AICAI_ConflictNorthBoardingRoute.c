// Fresh navmesh witnesses for the reverse of Stock medic's observed egress.
// The caller owns the exact 009 request and decides whether it is still current.
class AICAI_ConflictNorthBoardingRoute : AICAI_FootRoute
{
	protected int m_NavLegs, m_PhysicalLegs;

	static bool Build(ChimeraCharacter actor, AIPathfindingComponent pathfinding, AICAI_FootRouteAttempt attempt,
		array<vector> points, out string evidence)
	{
		evidence = "CONTEXT_UNAVAILABLE";
		if (!Replication.IsServer() || !actor || actor.IsDeleted() || actor.IsInVehicle() || !points || !attempt
			|| !AICAI_MovementAdapter.HasAuthority(actor) || !pathfinding || !pathfinding.GetNavmeshComponent())
			return false;
		BaseWorld world = actor.GetWorld();
		vector actual = actor.GetOrigin();
		vector target = attempt.GetDestination();
		if (!world || world.GetWorldTime() >= attempt.GetDeadline() || !AICAI_MovementRequest.IsFinitePosition(actual)
			|| !AICAI_MovementRequest.IsFinitePosition(target) || vector.DistanceXZ(actual, target) > 60)
			return false;
		AICAI_ConflictNorthBoardingRoute candidate = new AICAI_ConflictNorthBoardingRoute();
		return candidate.Find(actor, pathfinding, world, actual, target, points, evidence);
	}

	protected bool Find(ChimeraCharacter actor, AIPathfindingComponent pathfinding, BaseWorld world, vector actual, vector target,
		array<vector> points, out string evidence)
	{
		TraceSphere trace = CreateClearanceTrace(actor);
		vector start, goal;
		evidence = "START_PROJECTION_OR_CLEARANCE";
		if (!Project(pathfinding, actual, start) || !WithinFootprint(world, trace, actual, start))
			return false;
		evidence = "TARGET_PROJECTION_OR_CLEARANCE";
		if (!Project(pathfinding, target, goal) || !WithinFootprint(world, trace, goal, target))
			return false;

		array<vector> surveyed = { "1186.98 0.877306 3270.81", "1192.75 0.876401 3274.63", "1193.98 0.938671 3281.81" };
		array<vector> nodes = {};
		array<bool> projected = {};
		string availability;
		foreach (vector sample : surveyed)
		{
			vector onMesh;
			bool found = Project(pathfinding, sample, onMesh);
			nodes.Insert(onMesh);
			projected.Insert(found);
			availability += string.Format("%1", found);
		}
		int terminal = nodes.Count();
		nodes.Insert(goal);
		projected.Insert(true);

		// Build the verified suffixes, allowing a prefix or a blocked intermediate point to be skipped.
		array<int> nextNode = { -1, -1, -1 };
		for (int from = terminal - 1; from >= 0; from--)
		{
			if (!projected[from])
				continue;
			for (int to = from + 1; to <= terminal; to++)
			{
				if (!projected[to] || (to != terminal && nextNode[to] < 0)
					|| !VerifiedLeg(pathfinding, world, trace, nodes[from], nodes[to]))
					continue;
				nextNode[from] = to;
				break;
			}
		}
		for (int join = terminal - 1; join >= 0; join--)
		{
			if (nextNode[join] < 0 || !VerifiedLeg(pathfinding, world, trace, start, nodes[join]))
				continue;
			array<vector> candidate = {start};
			float length = vector.Distance(actual, start);
			vector previous = start;
			int node = join;
			while (node != terminal)
			{
				length += vector.Distance(previous, nodes[node]);
				previous = nodes[node];
				candidate.Insert(previous);
				node = nextNode[node];
			}
			length += vector.Distance(previous, goal) + vector.Distance(goal, target);
			if (length > 60)
				continue;
			candidate.Insert(goal);
			candidate.Insert(target);
			points.Clear();
			points.Copy(candidate);
			evidence = string.Format("VERIFIED join=%1 anchorProjection=%2 length=%3 navLegs=%4 physicalLegs=%5", join, availability,
				length, m_NavLegs, m_PhysicalLegs);
			return true;
		}
		evidence = string.Format("NO_VERIFIED_JOIN anchorProjection=%1 navLegs=%2 physicalLegs=%3", availability, m_NavLegs, m_PhysicalLegs);
		return false;
	}

	protected bool Project(AIPathfindingComponent pathfinding, vector origin, out vector point)
	{
		NavmeshWorldComponent navmesh = pathfinding.GetNavmeshComponent();
		return navmesh.IsTileLoaded(origin) && pathfinding.GetClosestPositionOnNavmesh(origin, "1 1 1", point)
			&& AICAI_MovementRequest.IsFinitePosition(point) && vector.DistanceXZ(origin, point) <= 0.5
			&& Math.AbsFloat(origin[1] - point[1]) <= 1 && navmesh.IsTileLoaded(point);
	}

	protected bool WithinFootprint(BaseWorld world, TraceSphere trace, vector start, vector end)
	{
		return vector.DistanceXZ(start, end) == 0 || SegmentClear(world, trace, start, end);
	}

	protected bool VerifiedLeg(AIPathfindingComponent pathfinding, BaseWorld world, TraceSphere trace, vector start, vector end)
	{
		vector hit;
		if (!pathfinding.RayTrace(start, end, hit))
			return false;
		m_NavLegs++;
		if (!WithinFootprint(world, trace, start, end))
			return false;
		m_PhysicalLegs++;
		return true;
	}
}
