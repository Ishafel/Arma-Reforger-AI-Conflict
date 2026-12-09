class AICAI_ConflictTransportPlan : Managed
{
	ref AICAI_RoadGraph Roads;
	ref AICAI_RoadGraphProfile Profile;
	int StartNode, DismountNode;
	vector DismountPosition;
}

class AICAI_ConflictTransportRoadPosition : Managed
{
	int Segment;
	float Fraction, Distance;
	vector Point;
}

// Starter map provider primitive for a measured exit on the same native road as the boarded vehicle.
// The caller supplies the current assignment's exit and the measured turning envelope for that corridor.
class AICAI_ConflictShortArlandRoad
{
	static AICAI_ConflictTransportPlan Build(Vehicle vehicle, vector exit, AICAI_RoadGraphProfile profile, float measuredRadius)
	{
		if (!Replication.IsServer() || !GetGame() || !vehicle || !vehicle.GetWorld() || !profile || !profile.IsValid() || !(measuredRadius > 0 && measuredRadius <= float.MAX)
			|| !AICAI_MovementRequest.IsFinitePosition(exit))
			return null;
		ChimeraAIWorld ai = ChimeraAIWorld.Cast(GetGame().GetAIWorld());
		if (!ai || !ai.GetRoadNetworkManager())
			return null;
		RoadNetworkManager roads = ai.GetRoadNetworkManager();
		BaseRoad startRoad, exitRoad;
		float startDistance, exitDistance;
		roads.GetClosestRoad(vehicle.GetOrigin(), startRoad, startDistance, true);
		roads.GetClosestRoad(exit, exitRoad, exitDistance, true);
		if (!startRoad || startRoad != exitRoad || startDistance > 5 || exitDistance > 2 || !profile.Fits(startRoad.GetWidth(), measuredRadius, 0))
			return null;
		array<vector> original = {};
		if (startRoad.GetPoints(original) < 2 || original.Count() < 2)
			return null;
		AICAI_ConflictTransportRoadPosition start = Project(original, vehicle.GetOrigin(), 2);
		AICAI_ConflictTransportRoadPosition finish = Project(original, exit, 1);
		if (!start || !finish || start.Distance > 5 || finish.Distance > 2)
			return null;
		vector nativeReachable;
		if (!roads.GetReachableWaypointInRoad(start.Point, finish.Point, 2, nativeReachable)
			|| vector.DistanceXZ(nativeReachable, finish.Point) > 2 || Math.AbsFloat(nativeReachable[1] - finish.Point[1]) > 1)
			return null;
		array<vector> path = {start.Point};
		bool forward = finish.Segment > start.Segment || (finish.Segment == start.Segment && finish.Fraction > start.Fraction);
		if (forward)
		{
			for (int index = start.Segment + 1; index <= finish.Segment; index++)
				path.Insert(original[index]);
		}
		else
		{
			for (int index = start.Segment; index > finish.Segment; index--)
				path.Insert(original[index]);
		}
		path.Insert(finish.Point);
		AICAI_RoadGraphEdge edge = new AICAI_RoadGraphEdge(1, 1, 2, startRoad.GetWidth(), measuredRadius, path);
		if (!edge.IsValid() || edge.GetLengthXZ() <= 5 || !edge.Fits(profile) || !Clear(vehicle, edge))
			return null;
		AICAI_ConflictTransportPlan plan = new AICAI_ConflictTransportPlan();
		plan.Roads = new AICAI_RoadGraph();
		array<ref AICAI_RoadGraphEdge> edges = {edge};
		array<ref AICAI_RoadGraphTurn> turns = {};
		if (!plan.Roads.Initialize(edges, turns))
			return null;
		plan.Profile = profile;
		plan.StartNode = 1;
		plan.DismountNode = 2;
		plan.DismountPosition = finish.Point;
		return plan;
	}

	protected static AICAI_ConflictTransportRoadPosition Project(array<vector> points, vector position, float heightLimit)
	{
		AICAI_ConflictTransportRoadPosition result;
		float closest = float.MAX;
		for (int index = 0; index + 1 < points.Count(); index++)
		{
			vector delta = points[index + 1] - points[index];
			vector offset = position - points[index];
			float horizontalSquared = delta[0] * delta[0] + delta[2] * delta[2];
			if (horizontalSquared <= 0.0025)
				continue;
			float fraction = Math.Clamp((offset[0] * delta[0] + offset[2] * delta[2]) / horizontalSquared, 0, 1);
			vector candidate = points[index] + delta * fraction;
			float distance = vector.DistanceXZ(position, candidate);
			if (Math.AbsFloat(candidate[1] - position[1]) > heightLimit || distance >= closest)
				continue;
			if (!result)
				result = new AICAI_ConflictTransportRoadPosition();
			closest = distance;
			result.Segment = index;
			result.Fraction = fraction;
			result.Distance = distance;
			result.Point = candidate;
		}
		return result;
	}

	protected static bool Clear(Vehicle vehicle, AICAI_RoadGraphEdge edge)
	{
		AICAI_VehicleDriveProfile dimensions = AICAI_VehicleDriveProfile.ForVehicle(vehicle);
		if (!dimensions)
			return false;
		array<IEntity> excluded = {vehicle};
		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(vehicle.FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return false;
		array<BaseCompartmentSlot> seats = {};
		manager.GetCompartments(seats);
		foreach (BaseCompartmentSlot seat : seats)
		{
			if (seat && seat.GetOccupant())
				excluded.Insert(seat.GetOccupant());
		}
		TraceSphere trace = new TraceSphere();
		trace.Flags = TraceFlags.ENTS;
		trace.TargetLayers = EPhysicsLayerDefs.Static | EPhysicsLayerDefs.Dynamic;
		trace.ExcludeArray = excluded;
		trace.Radius = dimensions.HalfWidth + 0.25;
		vector lift = Vector(0, trace.Radius, 0);
		for (int index = 0; index + 1 < edge.GetPointCount(); index++)
		{
			trace.Start = edge.GetPoint(index) + lift;
			trace.End = edge.GetPoint(index + 1) + lift;
			if (vehicle.GetWorld().TraceMove(trace) < 1)
				return false;
		}
		return true;
	}
}

// The match supplies a measured road corridor from the current vehicle to a safe, objective-related exit.
// A null plan leaves the native trip in control. The route source never changes the slot, lease or base.
class AICAI_ConflictTransportRouteSource : Managed
{
	protected static AICF_MatchController s_Match;
	protected static AICAI_ConflictTransportRouteSource s_Source;

	static bool Install(AICF_MatchController match, AICAI_ConflictTransportRouteSource source)
	{
		if (!Replication.IsServer() || !match || !source || match != AICF_MatchController.GetActiveController())
			return false;
		if (s_Match == match && s_Source && s_Source != source)
			return false;
		s_Match = match;
		s_Source = source;
		return true;
	}

	static void Uninstall(AICAI_ConflictTransportRouteSource source)
	{
		if (Replication.IsServer() && s_Source == source)
		{
			s_Source = null;
			s_Match = null;
		}
	}

	static AICAI_ConflictTransportRouteSource Active()
	{
		if (Replication.IsServer() && s_Match && s_Match == AICF_MatchController.GetActiveController())
			return s_Source;
		return null;
	}

	AICAI_ConflictTransportPlan Offer(AICF_TransportTrip trip, AICF_StrategicAssignmentSnapshot assignment,
		AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		return null;
	}
}

class AICAI_ConflictTransportOccupant : Managed
{
	ChimeraCharacter Bot;
	AIAgent Agent;
	BaseCompartmentSlot Seat;
	RplId ReplicationId;
}

// Stock keeps a vehicle manager record during BOARDING; its existence says nothing about the current actor action.
class AICAI_ConflictNativeVehicleUse
{
	static bool HasExactRecord(SCR_AIGroup group, SCR_AIGroupUtilityComponent utility, Vehicle vehicle, SCR_AIVehicleUsageComponent usage)
	{
		if (!group || group.IsDeleted() || !utility || utility.m_Owner != group || !utility.m_VehicleMgr
			|| !vehicle || vehicle.IsDeleted() || !usage || usage.GetOwner() != vehicle)
			return false;
		SCR_AIGroupVehicle record = utility.m_VehicleMgr.FindVehicle(vehicle);
		return record && record.GetEntity() == vehicle && record.GetVehicleUsageComponent() == usage;
	}

	protected static bool Live(AIActionBase action)
	{
		if (!action || action.GetRemoveAction() || action.GetActionIsSuspended())
			return false;
		EAIActionState state = action.GetActionState();
		return state == EAIActionState.RUNNING || state == EAIActionState.EVALUATED;
	}

	protected static bool GroupSeatAction(AIActionBase action, Vehicle vehicle)
	{
		if (!Live(action))
			return false;
		SCR_AIGetInActivity enter = SCR_AIGetInActivity.Cast(action);
		if (enter && enter.m_Vehicle.m_Value == vehicle)
			return true;
		SCR_AIGetOutActivity exit = SCR_AIGetOutActivity.Cast(action);
		return exit && exit.m_Vehicle.m_Value == vehicle;
	}

	protected static bool MemberSeatAction(AIActionBase action, Vehicle vehicle, IEntity actor)
	{
		if (!Live(action))
			return false;
		SCR_AIGetInVehicle enter = SCR_AIGetInVehicle.Cast(action);
		if (enter && enter.m_Vehicle.m_Value == vehicle)
			return true;
		SCR_AIGetOutVehicle exit = SCR_AIGetOutVehicle.Cast(action);
		return exit && (exit.m_Vehicle.m_Value == vehicle
			|| (!exit.m_Vehicle.m_Value && CompartmentAccessComponent.GetVehicleIn(actor) == vehicle));
	}

	static bool HasSeatAction(SCR_AIGroup group, SCR_AIGroupUtilityComponent utility, Vehicle vehicle, array<AIAgent> agents)
	{
		if (GroupSeatAction(utility.GetCurrentAction(), vehicle) || GroupSeatAction(utility.GetExecutedAction(), vehicle))
			return true;
		agents.Clear();
		group.GetAgents(agents);
		foreach (AIAgent agent : agents)
		{
			if (!agent || agent.GetParentGroup() != group)
				continue;
			IEntity actor = agent.GetControlledEntity();
			SCR_AIUtilityComponent member = SCR_AIUtilityComponent.Cast(agent.FindComponent(SCR_AIUtilityComponent));
			if (actor && !actor.IsDeleted() && member && (MemberSeatAction(member.GetCurrentAction(), vehicle, actor)
				|| MemberSeatAction(member.GetExecutedAction(), vehicle, actor)))
				return true;
		}
		return false;
	}

	protected static bool GroupVehicleMove(AIActionBase action)
	{
		SCR_AIMoveActivity movement = SCR_AIMoveActivity.Cast(action);
		return movement && Live(action) && movement.m_bUseVehicles.m_Value;
	}

	static bool HasDriveAction(SCR_AIGroupUtilityComponent utility, Vehicle vehicle, ChimeraCharacter pilot, AIControlComponent pilotAI)
	{
		if (!pilot || !pilotAI || vehicle.GetPilot() != pilot)
			return false;
		if (GroupVehicleMove(utility.GetCurrentAction()) || GroupVehicleMove(utility.GetExecutedAction()))
			return true;
		// The suspended pilot scheduler can retain an action snapshot. It cannot submit native drive input.
		if (!pilotAI.IsAIActivated())
			return false;
		AIAgent agent = pilotAI.GetControlAIAgent();
		if (!agent || agent.GetControlledEntity() != pilot)
			return false;
		SCR_AIUtilityComponent driver = SCR_AIUtilityComponent.Cast(agent.FindComponent(SCR_AIUtilityComponent));
		if (!driver)
			return false;
		AIActionBase current = driver.GetCurrentAction();
		AIActionBase executing = driver.GetExecutedAction();
		return (SCR_AIMoveBehaviorBase.Cast(current) && Live(current)) || (SCR_AIMoveBehaviorBase.Cast(executing) && Live(executing));
	}
}

// Owns only the road actuator. Stock boarding, dismount, strategic handoff and fleet cleanup retain authority.
class AICAI_ConflictTransportEntry : Managed
{
	protected static const ResourceName UAZ = "{259EE7B78C51B624}Prefabs/Vehicles/Wheeled/UAZ469/UAZ469.et";
	protected static const ResourceName BTR = "{C012BB3488BEA0C2}Prefabs/Vehicles/Wheeled/BTR70/BTR70.et";
	protected static const int ROAD_JOB = 1;
	protected static const int DRIVER_INTERVAL_MS = 25;
	protected static const float MAX_START_GAP = 5;
	protected static const float STOP_ZONE = 5;
	protected static ref map<EntityID, AICAI_ConflictTransportEntry> s_RoadOwners = new map<EntityID, AICAI_ConflictTransportEntry>();
	protected AICAI_ConflictTransportRouteSource m_Source;
	protected AICF_TransportTrip m_Trip;
	protected AICF_GroupSlot m_Slot;
	protected AICF_FactionFleet m_Fleet;
	protected SCR_AIGroup m_Group;
	protected SCR_CampaignMilitaryBaseComponent m_Target;
	protected Faction m_TargetOwner;
	protected AICF_VehicleLease m_Lease;
	protected Vehicle m_Vehicle;
	protected ChimeraCharacter m_Pilot;
	protected AIControlComponent m_PilotAI;
	protected ChimeraAIVehicleControlComponent m_VehicleAI;
	protected VehicleControllerComponent m_Engine;
	protected BaseCompartmentManagerComponent m_Compartments;
	protected SCR_AIVehicleUsageComponent m_Usage;
	protected SCR_AIGroupUtilityComponent m_GroupUtility;
	protected World m_World;
	protected ref AICAI_ConflictTransportPlan m_Plan;
	protected ref AICAI_MixedRoadTravel m_Road;
	protected ref AICAI_VehicleDriveScope m_DriveScope;
	protected ref AICAI_MixedRoadResult m_Result;
	protected ref array<ref AICAI_ConflictTransportOccupant> m_Occupants = {};
	protected ref array<AIWaypoint> m_Waypoints = {};
	protected ref array<AIAgent> m_NativeAgents = {};
	protected ref array<BaseCompartmentSlot> m_Seats = {};
	protected EntityID m_VehicleId;
	protected RplId m_VehicleRpl, m_GroupRpl;
	protected int m_GroupGeneration, m_TripGeneration, m_LeaseGeneration, m_VehicleGeneration;
	protected int m_AssignmentRevision, m_StrategicIntentRevision, m_OriginalDeadline;
	protected int m_EngineReadyBy;
	protected string m_Operation, m_Lifecycle, m_Failure;
	protected bool m_PilotPaused, m_VehiclePaused, m_Running, m_Closed;
	protected bool m_EngineStartRequested;

	static AICAI_ConflictTransportEntry Prepare(AICF_TransportTrip trip, AICF_TripOutcome board,
		AICF_StrategicAssignmentSnapshot assignment, AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		AICAI_ConflictTransportRouteSource source = AICAI_ConflictTransportRouteSource.Active();
		string enabled, variant;
		if (!source || !System.GetCLIParam("aicfOwnTransport", enabled) || enabled != "on"
			|| !System.GetCLIParam("aicfScenarioVariant", variant) || variant != "Stock" || !trip || !slot || !fleet || !faction || !assignment
			|| trip.GetPhase() != AICF_ETransportTripPhase.BOARDING || assignment.GetTargetKind() != AICF_EOrderTargetKind.BASE
			|| !trip.GetAssignment() || !trip.GetAssignment().MatchesAssignmentRevision(assignment) || !IsNativeBoardingProof(board))
			return null;
		string world = GetGame().GetWorldFile();
		if (world != "worlds/MP/CTI_Campaign_Arland.ent" && world != "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent")
			return null;
		AICF_VehicleLease lease = trip.GetLease();
		if (!lease || lease.GetState() != AICF_EVehicleLeaseState.ACTIVE || !lease.HasPhysicalAsset() || !lease.GetVehicle()
			|| (lease.GetPrefab() != UAZ && lease.GetPrefab() != BTR) || SCR_ResourceNameUtils.GetPrefabName(lease.GetVehicle()) != lease.GetPrefab())
			return null;
		AICAI_ConflictTransportPlan plan = source.Offer(trip, assignment, slot, fleet, faction);
		if (!plan || !plan.Roads || !plan.Profile || !plan.Profile.IsValid() || !AICAI_MovementRequest.IsFinitePosition(plan.DismountPosition))
		{
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=roadDeclined reason=NO_MEASURED_ROUTE vehicleAt=%2 objectiveAt=%3",
				trip.GetOperationId(), lease.GetVehicle().GetOrigin(), assignment.GetTargetPosition());
			return null;
		}
		AICAI_ConflictTransportEntry entry = new AICAI_ConflictTransportEntry();
		if (!entry.Capture(source, trip, slot, fleet, plan))
		{
			string reason = entry.NativeRoadFailure();
			if (reason.IsEmpty())
				reason = "CAPTURE_INELIGIBLE";
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=roadDeclined reason=%2", trip.GetOperationId(), reason);
			return null;
		}
		if (!entry.ValidateRoad())
		{
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=roadDeclined reason=ROAD_GEOMETRY_INELIGIBLE", trip.GetOperationId());
			return null;
		}
		return entry;
	}

	protected static bool IsNativeBoardingProof(AICF_TripOutcome outcome)
	{
		return outcome && outcome.GetKind() == AICF_ETripOutcomeKind.START_MOVEMENT
			&& (outcome.GetReason() == "BOARDING_COMPLETE" || outcome.GetReason() == "PRESET_EXACT_OCCUPANTS_CONFIRMED");
	}

	protected bool Capture(AICAI_ConflictTransportRouteSource source, AICF_TransportTrip trip, AICF_GroupSlot slot,
		AICF_FactionFleet fleet, AICAI_ConflictTransportPlan plan)
	{
		AICF_StrategicAssignmentSnapshot assignment = trip.GetAssignment();
		m_Source = source;
		m_Trip = trip;
		m_Slot = slot;
		m_Fleet = fleet;
		m_Group = assignment.GetGroup();
		m_Target = assignment.GetTargetBase();
		m_Lease = trip.GetLease();
		m_Vehicle = m_Lease.GetVehicle();
		m_Pilot = ChimeraCharacter.Cast(m_Vehicle.GetPilot());
		m_World = m_Vehicle.GetWorld();
		if (!m_Target || !m_Target.GetOwner() || !m_Group || !m_Pilot || !m_World)
			return false;
		m_TargetOwner = m_Target.GetFaction();
		m_Operation = trip.GetOperationId();
		m_GroupGeneration = trip.GetGroupGeneration();
		m_TripGeneration = trip.GetTripGeneration();
		m_LeaseGeneration = m_Lease.GetLeaseGeneration();
		m_VehicleGeneration = m_Lease.GetVehicleGeneration();
		m_Lifecycle = m_Lease.GetVehicleLifecycleId();
		m_VehicleId = m_Vehicle.GetID();
		m_VehicleRpl = MasterId(m_Vehicle);
		m_GroupRpl = MasterId(m_Group);
		m_AssignmentRevision = assignment.GetAssignmentRevision();
		m_StrategicIntentRevision = assignment.GetStrategicIntentRevision();
		m_OriginalDeadline = trip.GetAbsoluteDeadlineMs();
		m_Plan = plan;
		m_PilotAI = m_Pilot.GetAIControlComponent();
		m_VehicleAI = ChimeraAIVehicleControlComponent.Cast(m_Vehicle.FindComponent(ChimeraAIVehicleControlComponent));
		m_Engine = m_Vehicle.GetVehicleController();
		m_Compartments = BaseCompartmentManagerComponent.Cast(m_Vehicle.FindComponent(BaseCompartmentManagerComponent));
		m_Usage = SCR_AIVehicleUsageComponent.Cast(m_Vehicle.FindComponent(SCR_AIVehicleUsageComponent));
		m_GroupUtility = m_Group.GetGroupUtilityComponent();
		if (!TripAssetCurrent() || !m_PilotAI || !m_Engine || !m_PilotAI.IsAIActivated() || !m_Compartments
			|| !NativeRoadInactive() || System.GetTickCount() >= m_OriginalDeadline)
			return false;
		return CaptureSeats();
	}

	protected RplId MasterId(IEntity entity)
	{
		if (!entity || entity.IsDeleted() || entity.GetWorld() != m_World)
			return RplId.Invalid();
		RplComponent replication = RplComponent.Cast(entity.FindComponent(RplComponent));
		if (replication && replication.IsMaster())
			return replication.Id();
		return RplId.Invalid();
	}

	protected bool CaptureSeats()
	{
		if (m_Group.GetPlayerCount() != 0)
			return false;
		array<AIAgent> agents = {};
		m_Group.GetAgents(agents);
		bool includesPilot;
		foreach (AIAgent agent : agents)
		{
			if (!agent || agent.GetParentGroup() != m_Group)
				return false;
			ChimeraCharacter bot = ChimeraCharacter.Cast(agent.GetControlledEntity());
			RplId actorId = MasterId(bot);
			if (!actorId.IsValid())
				return false;
			CharacterControllerComponent character = bot.GetCharacterController();
			if (!character || character.IsPlayerControlled() || character.GetLifeState() != ECharacterLifeState.ALIVE)
				return false;
			CompartmentAccessComponent access = bot.GetCompartmentAccessComponent();
			if (!access || access.IsGettingIn() || access.IsGettingOut() || CompartmentAccessComponent.GetVehicleIn(bot) != m_Vehicle)
				return false;
			BaseCompartmentSlot seat = access.GetCompartment();
			if (!seat || seat.GetOccupant() != bot)
				return false;
			AICAI_ConflictTransportOccupant occupant = new AICAI_ConflictTransportOccupant();
			occupant.Bot = bot;
			occupant.Agent = agent;
			occupant.Seat = seat;
			occupant.ReplicationId = actorId;
			m_Occupants.Insert(occupant);
			includesPilot = includesPilot || (bot == m_Pilot && seat == m_Vehicle.GetPilotCompartmentSlot());
		}
		return includesPilot && ExactSeats();
	}

	protected bool ExactSeats()
	{
		if (!m_Vehicle || !m_Compartments || m_Vehicle.GetPilot() != m_Pilot || m_Group.GetPlayerCount() != 0 || m_Occupants.IsEmpty()
			|| m_Group.GetAgentsCount() != m_Occupants.Count())
			return false;
		foreach (AICAI_ConflictTransportOccupant occupant : m_Occupants)
		{
			ChimeraCharacter bot = occupant.Bot;
			if (MasterId(bot) != occupant.ReplicationId || !occupant.Agent || occupant.Agent.GetParentGroup() != m_Group
				|| occupant.Agent.GetControlledEntity() != bot || !occupant.Seat || occupant.Seat.GetOccupant() != bot)
				return false;
			CharacterControllerComponent character = bot.GetCharacterController();
			CompartmentAccessComponent access = bot.GetCompartmentAccessComponent();
			if (!character || character.IsPlayerControlled() || character.GetLifeState() != ECharacterLifeState.ALIVE || !access
				|| access.GetCompartment() != occupant.Seat || access.IsGettingOut() || access.IsGettingIn() || CompartmentAccessComponent.GetVehicleIn(bot) != m_Vehicle)
				return false;
		}
		m_Seats.Clear();
		m_Compartments.GetCompartments(m_Seats);
		int occupied;
		foreach (BaseCompartmentSlot seat : m_Seats)
		{
			if (seat && seat.GetOccupant())
				occupied++;
		}
		return occupied == m_Occupants.Count();
	}

	protected bool ValidateRoad()
	{
		AICAI_RoadGraphRoute route;
		if (m_Plan.Roads.FindRoute(m_Plan.StartNode, m_Plan.DismountNode, m_Plan.Profile, null, route, m_Vehicle.GetTransformAxis(2)) != AICAI_RoadGraphStatus.Found)
			return false;
		array<vector> points = {};
		return route && route.CopyPoints(points) && points.Count() > 1 && vector.DistanceXZ(points[0], m_Vehicle.GetOrigin()) <= MAX_START_GAP
			&& vector.DistanceXZ(points[points.Count() - 1], m_Plan.DismountPosition) <= 0.1;
	}

	protected bool TripAssetCurrent()
	{
		if (!GroupSlotCurrent() || !m_Trip || !m_Fleet || m_Trip.GetOperationId() != m_Operation
			|| m_Trip.GetTripGeneration() != m_TripGeneration || m_Trip.GetGroupGeneration() != m_GroupGeneration)
			return false;
		if (m_Fleet.GetFactionKey() != m_Trip.GetFactionKey() || m_Slot.GetSlotId() != m_Trip.GetSlotId()
			|| !m_Lease || m_Trip.GetLease() != m_Lease || m_Lease.GetState() != AICF_EVehicleLeaseState.ACTIVE
			|| m_Lease.GetVehicle() != m_Vehicle || !m_Fleet.OwnsVehicleLease(m_Lease))
			return false;
		if (!m_Lease.MatchesTripIdentity(m_Trip.GetFactionKey(), m_Trip.GetSlotId(), m_GroupGeneration, m_TripGeneration)
			|| m_Lease.GetLeaseGeneration() != m_LeaseGeneration || m_Lease.GetVehicleGeneration() != m_VehicleGeneration
			|| m_Lease.GetVehicleLifecycleId() != m_Lifecycle)
			return false;
		return m_VehicleRpl.IsValid() && MasterId(m_Vehicle) == m_VehicleRpl && m_Vehicle.GetID() == m_VehicleId;
	}

	protected bool GroupSlotCurrent()
	{
		return Replication.IsServer() && GetGame() && GetGame().GetWorld() == m_World && m_Slot && m_Group
			&& m_Slot.GetGroup() == m_Group && m_Slot.GetSpawnGeneration() == m_GroupGeneration
			&& m_GroupRpl.IsValid() && MasterId(m_Group) == m_GroupRpl;
	}

	protected bool NativeRoadInactive()
	{
		return NativeRoadFailure().IsEmpty();
	}

	protected string NativeRoadFailure()
	{
		if (!AICAI_ConflictNativeVehicleUse.HasExactRecord(m_Group, m_GroupUtility, m_Vehicle, m_Usage))
			return "NATIVE_VEHICLE_RECORD_UNAVAILABLE";
		if (AICF_VehicleBehaviorPolicy.Find(m_Vehicle))
			return "NATIVE_VEHICLE_BEHAVIOR_BOUND";
		if (m_Group.GetCurrentWaypoint() || (m_Trip && m_Trip.GetMovementState() && m_Trip.GetMovementState().GetRouteWaypoint()))
			return "NATIVE_TRANSIT_WAYPOINT_PRESENT";
		m_Waypoints.Clear();
		m_Group.GetWaypoints(m_Waypoints);
		if (!m_Waypoints.IsEmpty())
			return "NATIVE_TRANSIT_WAYPOINT_QUEUED";
		if (AICAI_ConflictNativeVehicleUse.HasSeatAction(m_Group, m_GroupUtility, m_Vehicle, m_NativeAgents))
			return "NATIVE_VEHICLE_SEAT_ACTION_ACTIVE";
		if (AICAI_ConflictNativeVehicleUse.HasDriveAction(m_GroupUtility, m_Vehicle, m_Pilot, m_PilotAI))
			return "NATIVE_VEHICLE_DRIVE_ACTION_ACTIVE";
		return string.Empty;
	}

	bool Begin()
	{
		if (m_Closed || m_Running || !Replication.IsServer() || AICAI_ConflictTransportRouteSource.Active() != m_Source
			|| !TripAssetCurrent() || m_Trip.GetPhase() != AICF_ETransportTripPhase.TRANSIT || !ExactSeats()
			|| s_RoadOwners.Get(m_VehicleId))
			return false;
		string nativeFailure = NativeRoadFailure();
		if (!nativeFailure.IsEmpty())
		{
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=roadBeginDeclined reason=%2", m_Operation, nativeFailure);
			return false;
		}
		int now = System.GetTickCount();
		if (now >= m_OriginalDeadline)
			return false;
		m_DriveScope = AICAI_VehicleDriveScope.Acquire(m_Vehicle, m_Pilot);
		if (!m_DriveScope)
			return false;
		s_RoadOwners.Set(m_VehicleId, this);
		m_PilotPaused = m_PilotAI.IsAIActivated();
		m_VehiclePaused = m_VehicleAI && m_VehicleAI.IsAIActivated();
		if (m_PilotPaused)
			m_PilotAI.DeactivateAI();
		if (m_VehiclePaused)
			m_VehicleAI.DeactivateAI();
		if (m_PilotAI.IsAIActivated() || (m_VehicleAI && m_VehicleAI.IsAIActivated()))
		{
			Close();
			return false;
		}
		m_EngineReadyBy = Math.Min(m_OriginalDeadline, now + 6500);
		if (!m_Engine.IsEngineOn())
		{
			m_EngineStartRequested = m_DriveScope.OwnsVehicle() && m_DriveScope.OwnsPilot() && m_Engine.StartEngine();
			PrintFormat("AICAI_CONFLICT_TRANSPORT operation=%1 vehicle=%2 accepted=%3 deadline=%4 stage=ENGINE_START",
				m_Operation, m_VehicleRpl.AsString(), m_EngineStartRequested, m_OriginalDeadline);
			if (!m_EngineStartRequested && !m_Engine.IsEngineOn())
			{
				m_Failure = "AICAI_ENGINE_START_DECLINED";
				return true;
			}
		}
		m_Running = true;
		GetGame().GetCallqueue().CallLater(DriveTick, DRIVER_INTERVAL_MS, true);
		return true;
	}

	protected bool StartRoad()
	{
		int remainingMs = m_OriginalDeadline - System.GetTickCount();
		if (remainingMs <= 0 || !m_DriveScope.OwnsVehicle() || !m_DriveScope.OwnsPilot())
			return false;
		AICAI_MixedRoadTravel road = new AICAI_MixedRoadTravel(m_Plan.Roads);
		if (!road.Begin(ROAD_JOB, m_Vehicle, m_Pilot, m_Plan.StartNode, m_Plan.DismountNode, m_Plan.Profile,
			m_World.GetWorldTime() + remainingMs, null, false, m_DriveScope))
			return false;
		m_Road = road;
		PrintFormat("AICAI_CONFLICT_TRANSPORT operation=%1 trip=%2 lease=%3 revision=%4 vehicle=%5 crew=%6 deadline=%7 stage=ROAD_CLAIMED",
			m_Operation, m_TripGeneration, m_LeaseGeneration, m_AssignmentRevision, m_VehicleRpl.AsString(), m_Occupants.Count(), m_OriginalDeadline);
		return true;
	}

	protected void CheckAssignment(AICF_StrategicAssignmentSnapshot observed)
	{
		if (!m_Running || !m_Failure.IsEmpty() || (m_Road && !m_Road.IsActive()))
			return;
		if (!m_Target || !m_Target.GetOwner() || m_Target.GetFaction() != m_TargetOwner)
			RequestStop("AICAI_TARGET_OWNER_CHANGED");
		else if (m_Slot.GetTargetBase() != m_Target || m_Slot.GetStrategicAssignmentRevision() != m_AssignmentRevision || m_Slot.GetPlayerStrategicIntentRevision() != m_StrategicIntentRevision
			|| (observed && (observed.GetTargetBase() != m_Target || observed.GetAssignmentRevision() != m_AssignmentRevision || observed.GetStrategicIntentRevision() != m_StrategicIntentRevision)))
			RequestStop("AICAI_ASSIGNMENT_CHANGED");
	}

	protected void RequestStop(string reason)
	{
		m_Failure = reason;
		if (m_Road)
			m_Road.Cancel(ROAD_JOB);
		else
			StopTicks();
	}

	protected void DriveTick()
	{
		if (!m_Running || m_Closed)
			return;
		string failure = VehicleFailure();
		string nativeFailure = NativeRoadFailure();
		if (!failure.IsEmpty())
			AbortRoad(failure);
		else if (!TripAssetCurrent() || m_Trip.GetPhase() != AICF_ETransportTripPhase.TRANSIT || AICAI_ConflictTransportRouteSource.Active() != m_Source
			|| !m_DriveScope || !m_DriveScope.OwnsVehicle() || !m_DriveScope.OwnsPilot())
			AbortRoad("AICAI_TRANSIT_AUTHORITY_LOST");
		else if (!m_PilotAI || !nativeFailure.IsEmpty() || m_PilotAI.IsAIActivated() || (m_VehicleAI && m_VehicleAI.IsAIActivated()))
		{
			if (nativeFailure.IsEmpty())
				nativeFailure = "NATIVE_DRIVER_OR_VEHICLE_AI_NOT_PAUSED";
			PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=roadDriveConflict reason=%2", m_Operation, nativeFailure);
			AbortRoad("AICAI_NATIVE_CONTROL_CONFLICT");
		}
		else if (!ExactSeats())
			AbortRoad("AICAI_CREW_CHANGED");
		else if (System.GetTickCount() >= m_OriginalDeadline)
		{
			string reason = m_Failure;
			if (reason.IsEmpty())
				reason = "AICAI_TRANSIT_DEADLINE";
			AbortRoad(reason);
		}
		else
		{
			CheckAssignment(null);
			if (!m_Running)
				return;
			if (!m_Road)
			{
				if (!m_Engine || System.GetTickCount() >= m_EngineReadyBy)
					AbortRoad("AICAI_ENGINE_START_TIMEOUT");
				else if (m_Engine.IsEngineOn() && !StartRoad())
					AbortRoad("AICAI_TRANSIT_BEGIN_REJECTED");
				return;
			}
			m_Road.Update();
			if (!m_Road.IsActive())
				StopTicks();
		}
	}

	protected string VehicleFailure()
	{
		if (!m_Vehicle || m_Vehicle.IsDeleted() || !m_Usage || m_Usage.GetDamageState() == EDamageState.DESTROYED)
			return "VEHICLE_DESTROYED";
		if (SCR_AIVehicleUsability.VehicleIsOnFire(m_Vehicle))
			return "VEHICLE_ON_FIRE";
		vector transform[4];
		m_Vehicle.GetWorldTransform(transform);
		if (transform[1][1] < 0.25)
			return "VEHICLE_OVERTURNED";
		// Match the native transit damage threshold for an actual loss of mobility.
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.GetDamageManager(m_Vehicle);
		if (damage && damage.GetMovementDamage() >= 1.0
			&& !SCR_AIVehicleUsability.VehicleCanMove(m_Vehicle, damage)
			&& SCR_DamageManagerComponent.GetDamageManager(m_Vehicle) == damage)
			return "VEHICLE_MOVEMENT_DESTROYED";
		return string.Empty;
	}

	protected void AbortRoad(string reason)
	{
		m_Failure = reason;
		if (m_Road)
			m_Road.Shutdown();
		StopTicks();
	}

	protected void StopTicks()
	{
		m_Running = false;
		if (GetGame())
			GetGame().GetCallqueue().Remove(DriveTick);
		if (m_Road)
			m_Result = m_Road.Read();
	}

	AICF_TripOutcome ReadOutcome(AICF_StrategicAssignmentSnapshot observed, string causationId)
	{
		CheckAssignment(observed);
		if (m_Running)
		{
			if (!m_Road)
				return AICF_TripOutcome.Wait("AICAI_WAITING_FOR_ENGINE", causationId);
			return AICF_TripOutcome.Wait("AICAI_ROAD_ACTIVE", causationId);
		}
		if (m_Failure.IsEmpty())
			m_Failure = VehicleFailure();
		if (m_Failure.IsEmpty() && (!m_Target || !m_Target.GetOwner() || m_Target.GetFaction() != m_TargetOwner))
			m_Failure = "AICAI_TARGET_OWNER_CHANGED";
		if (m_Failure.IsEmpty() && (m_Slot.GetTargetBase() != m_Target || m_Slot.GetStrategicAssignmentRevision() != m_AssignmentRevision
			|| m_Slot.GetPlayerStrategicIntentRevision() != m_StrategicIntentRevision))
			m_Failure = "AICAI_ASSIGNMENT_CHANGED";
		if (m_Failure.IsEmpty() && (!TripAssetCurrent() || !NativeRoadInactive() || !ExactSeats()))
			m_Failure = "AICAI_TRANSIT_HANDOFF_CHANGED";
		if (m_Failure.IsEmpty() && System.GetTickCount() >= m_OriginalDeadline)
			m_Failure = "AICAI_TRANSIT_DEADLINE";
		bool stopped = m_Result && m_Result.Drive && m_Result.Drive.Stopped && CurrentlyStopped();
		if (m_Failure.IsEmpty() && m_Result && m_Result.State == AICAI_MixedRoadState.Arrived && stopped
			&& vector.DistanceXZ(m_Result.Drive.StopPosition, m_Plan.DismountPosition) <= STOP_ZONE)
		{
			PrintFormat("AICAI_CONFLICT_TRANSPORT operation=%1 vehicle=%2 position=%3 progress=%4 replans=%5 stopped=1 stage=ROAD_STOP_CONFIRMED",
				m_Operation, m_VehicleRpl.AsString(), m_Result.Drive.StopPosition, m_Result.Progress, m_Result.Replans);
			return AICF_TripOutcome.StartDismount("AICAI_011_STOP_CONFIRMED", causationId);
		}
		if (m_Failure.IsEmpty())
		{
			m_Failure = "AICAI_STOP_UNCONFIRMED";
			if (m_Result && m_Result.Reason != AICAI_MixedRoadReason.None)
				m_Failure = "AICAI_ROAD_" + typename.EnumToString(AICAI_MixedRoadReason, m_Result.Reason);
		}
		if (m_Result && m_Result.Drive)
			PrintFormat("AICAI_CONFLICT_TRANSPORT operation=%1 stage=ROAD_DRIVE_RESULT reason=%2 stopReason=%3 speed=%4 writes=%5 progress=%6 engineOn=%7",
				m_Operation, typename.EnumToString(AICAI_VehicleDriveReason, m_Result.Drive.Reason),
				typename.EnumToString(AICAI_VehicleDriveReason, m_Result.Drive.StopReason), m_Result.Drive.Speed,
				m_Result.Drive.WriteCount, m_Result.Progress, m_Engine && m_Engine.IsEngineOn());
		PrintFormat("AICAI_CONFLICT_TRANSPORT operation=%1 vehicle=%2 reason=%3 stopped=%4 stage=ROAD_FAILED", m_Operation, m_VehicleRpl.AsString(), m_Failure, stopped);
		return AICF_TripOutcome.FallbackToFoot(m_Failure, causationId);
	}

	protected bool CurrentlyStopped()
	{
		if (!m_Vehicle || !m_Vehicle.GetPhysics())
			return false;
		vector velocity = m_Vehicle.GetPhysics().GetVelocity();
		velocity[1] = 0;
		return velocity.Length() <= 0.1 && vector.DistanceXZ(m_Vehicle.GetOrigin(), m_Plan.DismountPosition) <= STOP_ZONE;
	}

	void Close()
	{
		if (m_Closed)
			return;
		m_Closed = true;
		m_Running = false;
		if (GetGame())
			GetGame().GetCallqueue().Remove(DriveTick);
		if (m_Road && m_Road.IsActive())
			m_Road.Shutdown();
		if (s_RoadOwners.Get(m_VehicleId) == this && m_DriveScope && GroupSlotCurrent())
		{
			if (!m_Road && m_EngineStartRequested && m_Engine && m_DriveScope.OwnsVehicle() && MasterId(m_Vehicle) == m_VehicleRpl)
				m_Engine.StopEngine();
			RestorePilotAI();
			if (m_DriveScope.OwnsVehicle() && m_VehiclePaused && m_VehicleAI && MasterId(m_Vehicle) == m_VehicleRpl && !m_VehicleAI.IsAIActivated())
				m_VehicleAI.ActivateAI();
		}
		if (s_RoadOwners.Get(m_VehicleId) == this)
			s_RoadOwners.Remove(m_VehicleId);
		if (m_DriveScope)
			m_DriveScope.Release();
		m_DriveScope = null;
	}

	protected void RestorePilotAI()
	{
		if (!m_DriveScope.OwnsPilot() || !m_PilotPaused || !m_PilotAI || !MasterId(m_Pilot).IsValid()
			|| m_Pilot.GetAIControlComponent() != m_PilotAI || m_PilotAI.IsAIActivated())
			return;
		IEntity occupied = CompartmentAccessComponent.GetVehicleIn(m_Pilot);
		if (!occupied || (occupied == m_Vehicle && MasterId(m_Vehicle) == m_VehicleRpl && m_Vehicle.GetPilot() == m_Pilot))
			m_PilotAI.ActivateAI();
	}
}

modded class AICF_TransportTripController
{
	protected ref map<string, ref AICAI_ConflictTransportEntry> m_AICAI_RoadTrips = new map<string, ref AICAI_ConflictTransportEntry>();

	override protected AICF_TripOutcome StartOrReconcileMovement(AICF_TransportTrip trip, AICF_TripOutcome outcome,
		AICF_StrategicAssignmentSnapshot currentAssignment, AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		AICAI_ConflictTransportEntry entry = AICAI_ConflictTransportEntry.Prepare(trip, outcome, currentAssignment, slot, fleet, faction);
		if (!entry)
			return super.StartOrReconcileMovement(trip, outcome, currentAssignment, slot, fleet, faction);
		string cause = outcome.GetCausationId();
		if (m_AICAI_RoadTrips.Contains(trip.GetOperationId()) || !TransitionTo(trip, AICF_ETransportTripPhase.TRANSIT, outcome.GetReason(), cause))
			return ApplyOutcome(trip, AICF_TripOutcome.TerminalFailClosed("AICAI_TRANSIT_CLAIM_REJECTED", cause), currentAssignment, slot, fleet, faction);
		if (!entry.Begin())
			return ApplyOutcome(trip, AICF_TripOutcome.FallbackToFoot("AICAI_TRANSIT_BEGIN_REJECTED", cause), currentAssignment, slot, fleet, faction);
		m_AICAI_RoadTrips.Set(trip.GetOperationId(), entry);
		return AICF_TripOutcome.Wait("AICAI_ROAD_ACTIVE", cause);
	}

	override protected AICF_TripOutcome ApplyCurrentRetarget(AICF_TransportTrip trip, AICF_StrategicAssignmentSnapshot currentAssignment,
		AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		AICAI_ConflictTransportEntry entry = m_AICAI_RoadTrips.Get(trip.GetOperationId());
		if (!entry)
			return super.ApplyCurrentRetarget(trip, currentAssignment, slot, fleet, faction);
		AICF_TripOutcome outcome = entry.ReadOutcome(currentAssignment, trip.GetCausationId());
		if (outcome && outcome.GetKind() == AICF_ETripOutcomeKind.START_DISMOUNT && outcome.GetReason() == "AICAI_011_STOP_CONFIRMED")
			slot.AICAI_RecordOwnedRoadStop(trip);
		return ApplyOutcome(trip, outcome, currentAssignment, slot, fleet, faction);
	}

	override protected AICF_TripOutcome TickHandoff(AICF_TransportTrip trip, AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		AICF_TripOutcome outcome = super.TickHandoff(trip, slot, faction);
		if (slot && outcome && outcome.GetKind() == AICF_ETripOutcomeKind.COMPLETE_TRIP && outcome.GetReason() == "HANDOFF_STRICT_PROOF_COMPLETE")
			slot.AICAI_CommitOwnedRoadHandoff(trip);
		return outcome;
	}

	override protected bool ExitTransit(AICF_TransportTrip trip, string reason)
	{
		AICAI_ConflictTransportEntry entry = m_AICAI_RoadTrips.Get(trip.GetOperationId());
		if (entry)
		{
			entry.Close();
			m_AICAI_RoadTrips.Remove(trip.GetOperationId());
		}
		return super.ExitTransit(trip, reason);
	}
}

modded class AICF_GroupSlot
{
	protected string m_AICAI_StoppedRoadOperation;
	protected int m_AICAI_StoppedRoadGeneration, m_AICAI_CompletedRoadRevision;

	void AICAI_RecordOwnedRoadStop(AICF_TransportTrip trip)
	{
		if (!Replication.IsServer() || !trip || trip.GetGroupGeneration() != GetSpawnGeneration())
			return;
		m_AICAI_StoppedRoadOperation = trip.GetOperationId();
		m_AICAI_StoppedRoadGeneration = trip.GetGroupGeneration();
		m_AICAI_CompletedRoadRevision = 0;
	}

	void AICAI_CommitOwnedRoadHandoff(AICF_TransportTrip trip)
	{
		if (!Replication.IsServer() || !trip || m_AICAI_StoppedRoadOperation != trip.GetOperationId()
			|| m_AICAI_StoppedRoadGeneration != GetSpawnGeneration() || !trip.GetAssignment() || trip.GetAssignment().GetGroup() != GetGroup()
			|| trip.GetAssignment().GetStrategicIntentRevision() != GetStrategicIntentRevision())
			return;
		m_AICAI_CompletedRoadRevision = GetStrategicAssignmentRevision();
		PrintFormat("AICAI_CONFLICT_TRANSPORT trip=%1 phase=footEligible group=%2 generation=%3 assignment=%4",
			m_AICAI_StoppedRoadOperation, GetGroup().GetID(), GetSpawnGeneration(), m_AICAI_CompletedRoadRevision);
	}

	void AICAI_ReadFootHandoffAudit(out string operation, out int stoppedGeneration, out int completedRevision)
	{
		operation = m_AICAI_StoppedRoadOperation;
		stoppedGeneration = m_AICAI_StoppedRoadGeneration;
		completedRevision = m_AICAI_CompletedRoadRevision;
	}

	string AICAI_CompletedRoadTrip()
	{
		if (m_AICAI_StoppedRoadGeneration != GetSpawnGeneration() || !m_AICAI_CompletedRoadRevision
			|| m_AICAI_CompletedRoadRevision != GetStrategicAssignmentRevision())
			return string.Empty;
		return m_AICAI_StoppedRoadOperation;
	}
}
