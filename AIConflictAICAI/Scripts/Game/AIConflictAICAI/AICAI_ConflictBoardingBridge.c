class AICAI_ConflictBoardingMember : Managed
{
	ChimeraCharacter Actor;
	BaseCompartmentSlot Seat;
	AIPathfindingComponent Pathfinding;
	int Position, LastOrder;
	ref array<ref AICAI_BoardingCandidate> Doors = {};
	ref AICAI_BoardingController Controller;
	ref AICAI_BoardingSnapshot Seated;
}

// Exclusively replaces the per-member boarding work inside one native BOARDING phase.
class AICAI_ConflictBoardingBridge : AICAI_ScenarioGroupAuthority
{
	protected static const ResourceName UAZ = "{259EE7B78C51B624}Prefabs/Vehicles/Wheeled/UAZ469/UAZ469.et";
	protected static const ResourceName BTR = "{C012BB3488BEA0C2}Prefabs/Vehicles/Wheeled/BTR70/BTR70.et";
	protected static const int COUNT = 3;
	protected static const int UPDATE_MS = 40;
	// Match the owned Stock foot route's bounded search distance.
	protected static const float MAX_APPROACH_METRES = 60;
	protected static const float MAX_WAIT_PROJECTION_METRES = 0.65;
	protected static ref map<string, ref AICAI_ConflictBoardingBridge> s_Active = new map<string, ref AICAI_ConflictBoardingBridge>();
	protected AICF_MatchController m_Match;
	protected AICF_GroupSlot m_Slot;
	protected AICF_TransportTrip m_Trip;
	protected AICF_VehicleLease m_Lease;
	protected SCR_AIGroup m_Group;
	protected SCR_CampaignMilitaryBaseComponent m_Objective;
	protected Faction m_ObjectiveOwner;
	protected Vehicle m_Vehicle;
	protected BaseCompartmentSlot m_PilotSeat;
	protected World m_World;
	protected RplId m_GroupRpl, m_VehicleRpl;
	protected EntityID m_VehicleId;
	protected int m_Epoch, m_Generation, m_TripGeneration, m_LeaseGeneration, m_AssetGeneration;
	protected int m_PresetRevision, m_TripDeadlineMs, m_PhaseDeadlineMs;
	protected float m_Deadline;
	protected string m_Operation, m_AssetLifecycle, m_Failure;
	protected int m_OnSeat;
	protected bool m_Started, m_Closed, m_InputsReleased;
	protected ref AICF_StrategicAssignmentSnapshot m_Assignment;
	protected ref AICAI_ScenarioGroupLocomotion m_Permit;
	protected ref AICAI_OrderController m_Orders;
	protected ref AICAI_BoardingReservations m_Book;
	protected AICAI_OrderIssuer m_Issuer;
	protected ref array<BaseCompartmentSlot> m_SeatTopology = {};
	protected ref array<AIWaypoint> m_NativeWaypoints = {};
	protected ref array<AIAgent> m_NativeAgents = {};
	protected ref array<ref AICAI_ConflictBoardingMember> m_Members = {};

	static bool Enabled()
	{
		if (!Replication.IsServer() || !GetGame())
			return false;
		string bridge, variant, own, transport;
		string world = GetGame().GetWorldFile();
		return (world == "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent" || world == "worlds/MP/CTI_Campaign_Arland.ent")
			&& System.GetCLIParam("aicfOwnBoardingBridge", bridge) && bridge == "on"
			&& System.GetCLIParam("aicfScenarioVariant", variant) && variant == "Stock"
			&& System.GetCLIParam("aicfOwnTransport", transport) && transport == "on"
			&& System.GetCLIParam("aicfOwnBots", own) && own == "on";
	}

	static AICAI_ConflictBoardingBridge Find(AICF_TransportTrip trip)
	{
		if (!trip || s_Active.IsEmpty())
			return null;
		AICAI_ConflictBoardingBridge bridge = s_Active.Get(trip.GetOperationId());
		if (bridge && bridge.m_Trip == trip)
			return bridge;
		return null;
	}

	static bool HasLiveWork(string operation)
	{
		AICAI_ConflictBoardingBridge bridge = s_Active.Get(operation);
		return bridge && bridge.m_Started && bridge.m_Failure.IsEmpty() && bridge.Current() && !bridge.Expired();
	}

	static void StopMatch(AICF_MatchController match)
	{
		array<ref AICAI_ConflictBoardingBridge> entries = {};
		foreach (string operation, AICAI_ConflictBoardingBridge entry : s_Active)
		{
			if (entry && entry.m_Match == match)
				entries.Insert(entry);
		}
		foreach (AICAI_ConflictBoardingBridge bridge : entries)
			bridge.Close("MATCH_STOPPED");
	}

	static AICAI_ConflictBoardingBridge Claim(AICF_TransportTrip trip, AICF_VehicleLease lease, SCR_AIGroup group,
		AICF_VehicleBoardingState state, int phaseDeadlineMs, out string reason)
	{
		if (!trip || !lease || !group || !state || state.GetStartedAtMs() > 0
			|| (state.GetTokens() && state.GetTokens().Count() != 0) || s_Active.Contains(trip.GetOperationId()))
		{
			reason = "NATIVE_BOARDING_ALREADY_BEGUN";
			return null;
		}
		AICAI_ConflictBoardingBridge bridge = new AICAI_ConflictBoardingBridge();
		if (!bridge.Capture(trip, lease, group, phaseDeadlineMs, reason) || !bridge.OpenOrders(reason))
		{
			bridge.Close(reason);
			return null;
		}
		s_Active.Set(bridge.m_Operation, bridge);
		return bridge;
	}

	protected bool Capture(AICF_TransportTrip trip, AICF_VehicleLease lease, SCR_AIGroup group, int phaseDeadlineMs, out string reason)
	{
		reason = "TRIP_OR_PRESET_INELIGIBLE";
		AICF_GroupSlot slot = trip.GetVehiclePresetSlot();
		AICF_VehiclePreset preset = trip.GetVehiclePreset();
		string side, vehicleCase;
		if (!slot || slot.GetSlotId() != 0 || slot.AICAI_GetInitialOwnRosterSize() != COUNT || !preset
			|| !System.GetCLIParam("aicfOwnFormationSide", side) || (side != "US" && side != "USSR") || side != trip.GetFactionKey()
			|| !System.GetCLIParam("aicfOwnInitialVehicle", vehicleCase) || (vehicleCase != "btr" && vehicleCase != "uaz")
			|| preset.m_sFaction != side || !trip.IsVehiclePresetCurrent())
			return false;
		ResourceName expected = BTR;
		if (vehicleCase == "uaz")
			expected = UAZ;
		Vehicle vehicle = lease.GetVehicle();
		RplComponent network;
		if (vehicle)
			network = vehicle.GetRplComponent();
		reason = "VEHICLE_PREFAB_OR_AUTHORITY_CHANGED";
		if (!vehicle || !network || !network.IsMaster() || !network.Id().IsValid() || lease.GetPrefab() != expected
			|| preset.m_sPrefab != expected || SCR_ResourceNameUtils.GetPrefabName(vehicle) != expected)
			return false;

		m_Match = AICF_MatchController.GetActiveController();
		m_Slot = slot;
		m_Group = group;
		RplComponent groupNetwork = RplComponent.Cast(group.FindComponent(RplComponent));
		reason = "GROUP_AUTHORITY_UNAVAILABLE";
		if (!groupNetwork || !groupNetwork.IsMaster() || !groupNetwork.Id().IsValid())
			return false;
		m_GroupRpl = groupNetwork.Id();
		m_Trip = trip;
		m_Lease = lease;
		m_Vehicle = vehicle;
		m_VehicleId = vehicle.GetID();
		m_VehicleRpl = network.Id();
		m_World = vehicle.GetWorld();
		m_Assignment = trip.GetAssignment();
		if (m_Assignment)
			m_Objective = m_Assignment.GetTargetBase();
		if (m_Objective)
			m_ObjectiveOwner = m_Objective.GetFaction();
		if (m_Match)
			m_Epoch = m_Match.AICAI_ConflictMatchEpoch();
		m_Generation = trip.GetGroupGeneration();
		m_TripGeneration = trip.GetTripGeneration();
		m_LeaseGeneration = lease.GetLeaseGeneration();
		m_AssetGeneration = lease.GetVehicleGeneration();
		m_Operation = trip.GetOperationId();
		m_AssetLifecycle = lease.GetVehicleLifecycleId();
		m_PresetRevision = trip.GetVehiclePresetRevision();
		m_TripDeadlineMs = trip.GetAbsoluteDeadlineMs();
		m_PhaseDeadlineMs = phaseDeadlineMs;
		int remaining = m_PhaseDeadlineMs - System.GetTickCount();
		reason = ContextFailure();
		if (!reason.IsEmpty())
			return false;
		if (remaining <= 0)
		{
			reason = "BOARDING_DEADLINE_EXPIRED";
			return false;
		}
		m_Deadline = m_World.GetWorldTime() + remaining;
		return CaptureAssignedSeats(preset, reason);
	}

	protected bool Current()
	{
		return ContextFailure().IsEmpty();
	}

	protected string ContextFailure()
	{
		if (m_Closed || !GetGame() || GetGame().GetWorld() != m_World || !Replication.IsServer()
			|| !m_Match || AICF_MatchController.GetActiveController() != m_Match)
			return "MATCH_INACTIVE";
		if (m_Epoch <= 0 || m_Match.AICAI_ConflictMatchEpoch() != m_Epoch || !m_Group || m_Group.IsDeleted())
			return "MATCH_OR_GROUP_CHANGED";
		if (m_Group.GetWorld() != m_World || m_Group.GetPlayerCount() != 0
			|| m_Group.GetAgentsCount() != COUNT || m_Group.GetCurrentWaypoint())
			return "GROUP_ROSTER_OR_NATIVE_WAYPOINT_CHANGED";
		if (!m_Slot || !m_Slot.IsCombatReady() || m_Slot.GetGroup() != m_Group
			|| m_Slot.GetSpawnGeneration() != m_Generation || m_Slot.GetWaypoint())
			return "SLOT_ROSTER_OR_NATIVE_WAYPOINT_CHANGED";
		if (!m_Trip || !m_Match.AICAI_OwnTransportTrip(m_Slot, m_Trip) || !m_Assignment || !m_Objective
			|| m_Objective.GetFaction() != m_ObjectiveOwner || m_Slot.GetTargetBase() != m_Objective)
			return "TRIP_OR_BASE_OWNER_CHANGED";
		if (m_Slot.GetStrategicAssignmentRevision() != m_Assignment.GetAssignmentRevision()
			|| m_Slot.GetStrategicIntentRevision() != m_Assignment.GetStrategicIntentRevision())
			return "STRATEGIC_REVISION_CHANGED";
		if (m_Trip.GetPhase() != AICF_ETransportTripPhase.BOARDING || m_Trip.GetOperationId() != m_Operation
			|| m_Trip.GetTripGeneration() != m_TripGeneration || m_Trip.GetGroupGeneration() != m_Generation)
			return "BOARDING_PHASE_CHANGED";
		if (!m_Assignment.MatchesAssignmentRevision(m_Trip.GetAssignment()) || !m_Trip.IsVehiclePresetCurrent()
			|| m_Trip.GetVehiclePresetRevision() != m_PresetRevision || m_Trip.GetAbsoluteDeadlineMs() != m_TripDeadlineMs)
			return "TRIP_PRESET_OR_DEADLINE_CHANGED";
		if (!m_Lease || m_Trip.GetLease() != m_Lease || m_Lease.GetState() != AICF_EVehicleLeaseState.ACTIVE
			|| !m_Match.AICAI_StockBoardingOwnsLease(m_Trip, m_Lease))
			return "NATIVE_LEASE_UNAVAILABLE";
		if (m_Lease.GetLeaseGeneration() != m_LeaseGeneration || m_Lease.GetVehicleGeneration() != m_AssetGeneration
			|| m_Lease.GetVehicleLifecycleId() != m_AssetLifecycle || m_Lease.GetVehicle() != m_Vehicle)
			return "NATIVE_LEASE_GENERATION_CHANGED";
		if (!m_Vehicle || m_Vehicle.IsDeleted() || m_Vehicle.GetID() != m_VehicleId)
			return "LEASE_VEHICLE_UNAVAILABLE";
		RplComponent groupNetwork = RplComponent.Cast(m_Group.FindComponent(RplComponent));
		RplComponent vehicleNetwork = m_Vehicle.GetRplComponent();
		if (!groupNetwork || !groupNetwork.IsMaster() || groupNetwork.Id() != m_GroupRpl
			|| !vehicleNetwork || !vehicleNetwork.IsMaster() || vehicleNetwork.Id() != m_VehicleRpl)
			return "GROUP_OR_VEHICLE_AUTHORITY_CHANGED";
		SCR_AIGroupUtilityComponent utility = m_Group.GetGroupUtilityComponent();
		SCR_AIVehicleUsageComponent usage = SCR_AIVehicleUsageComponent.Cast(m_Vehicle.FindComponent(SCR_AIVehicleUsageComponent));
		if (!AICAI_ConflictNativeVehicleUse.HasExactRecord(m_Group, utility, m_Vehicle, usage))
			return "NATIVE_VEHICLE_RECORD_UNAVAILABLE";
		AICF_VehicleBoardingState state = m_Trip.GetBoardingState();
		if (!state || (state.GetTokens() && state.GetTokens().Count() != 0))
			return "NATIVE_BOARDING_TOKEN_ACTIVE";
		m_NativeWaypoints.Clear();
		m_Group.GetWaypoints(m_NativeWaypoints);
		if (!m_NativeWaypoints.IsEmpty())
			return "NATIVE_BOARDING_WAYPOINT_QUEUED";
		if (AICF_VehicleBehaviorPolicy.Find(m_Vehicle))
			return "NATIVE_VEHICLE_BEHAVIOR_BOUND";
		if (AICAI_ConflictNativeVehicleUse.HasSeatAction(m_Group, utility, m_Vehicle, m_NativeAgents))
			return "NATIVE_VEHICLE_SEAT_ACTION_ACTIVE";
		if (usage.GetDamageState() == EDamageState.DESTROYED || SCR_AIVehicleUsability.VehicleIsOnFire(m_Vehicle))
			return "BOARDING_VEHICLE_DAMAGED";
		return string.Empty;
	}

	override bool IsCurrent(SCR_AIGroup group, int matchEpoch, int generation)
	{
		return group == m_Group && matchEpoch == m_Epoch && generation == m_Generation && Current() && !Expired();
	}

	protected bool Expired()
	{
		return !m_World || System.GetTickCount() >= m_PhaseDeadlineMs || m_World.GetWorldTime() >= m_Deadline;
	}

	protected bool CaptureAssignedSeats(AICF_VehiclePreset preset, out string reason)
	{
		AICF_VehiclePreset.Collect(m_Vehicle, m_SeatTopology);
		if (!preset.ValidateRoster(m_Slot, m_SeatTopology, reason))
			return false;
		reason = "NATIVE_SEAT_OR_ROSTER_BUSY";
		array<ChimeraCharacter> seen = {};
		SCR_AIVehicleUsageComponent usage = SCR_AIVehicleUsageComponent.Cast(m_Vehicle.FindComponent(SCR_AIVehicleUsageComponent));
		BaseCompartmentSlot nativePilot;
		if (usage)
			nativePilot = usage.GetPilotCompartmentSlot();
		foreach (int seatIndex, BaseCompartmentSlot seat : m_SeatTopology)
		{
			if (!seat || seat.GetOccupant() || seat.IsReserved())
				return false;
			int position = preset.m_aMembers[seatIndex];
			if (position < 0)
				continue;
			ChimeraCharacter actor = ChimeraCharacter.Cast(m_Trip.VehiclePresetMember(position));
			if (seen.Contains(actor))
			{
				reason = "DUPLICATE_PRESET_MEMBER";
				return false;
			}
			string refusal;
			AICAI_ConflictBoardingMember member = DryRunSeat(actor, seat, position, refusal);
			if (!member)
			{
				reason = refusal + "_PRESET_SEAT_" + position.ToString();
				return false;
			}
			seen.Insert(actor);
			if (seat.GetType() == ECompartmentType.PILOT)
			{
				if (m_PilotSeat || (nativePilot && nativePilot != seat))
				{
					reason = "NATIVE_PRESET_PILOT_SLOT_MISMATCH";
					return false;
				}
				m_PilotSeat = seat;
			}
			m_Members.Insert(member);
		}
		if (!m_PilotSeat)
		{
			reason = "NATIVE_PRESET_PILOT_SLOT_UNASSIGNED";
			return false;
		}
		reason = "NATIVE_PRESET_SHAPE_CHANGED";
		return m_Members.Count() == COUNT;
	}

	protected AICAI_ConflictBoardingMember DryRunSeat(ChimeraCharacter actor, BaseCompartmentSlot seat, int position, out string reason)
	{
		reason = "BOARDING_ACTOR_NOT_AUTHORITATIVE";
		if (!AICF_VehicleBoardingMutationFence.IsAuthoritativeAIEntity(actor) || !actor.FindComponent(AICAI_LocomotionComponent))
			return null;
		reason = "BOARDING_COMPARTMENT_UNAVAILABLE";
		if (!seat.GetManager() || seat.IsGetInLockedFor(actor) || !seat.IsCompartmentAccessible())
			return null;
		reason = "BOARDING_ACTOR_NOT_READY";
		AIAgent agent = AICAI_MovementAdapter.FindAgent(actor);
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(actor.GetCompartmentAccessComponent());
		if (!agent || agent.GetParentGroup() != m_Group || !agent.GetMovementComponent() || !access
			|| access.IsInCompartment() || access.IsGettingIn() || access.IsGettingOut() || access.IsSwitchingSeatsAnim()
			|| CompartmentAccessComponent.GetVehicleIn(actor))
			return null;
		reason = "BOARDING_ACTOR_NAVMESH_UNAVAILABLE";
		AIPathfindingComponent pathfinding = agent.GetMovementComponent().GetPathfindingComponent();
		if (!pathfinding || !pathfinding.GetNavmeshComponent())
			return null;

		AICAI_ConflictBoardingMember member = new AICAI_ConflictBoardingMember();
		member.Actor = actor;
		member.Position = position;
		member.Seat = seat;
		member.Pathfinding = pathfinding;
		array<int> available = {};
		seat.GetAvailableDoorIndices(available);
		reason = "NO_COMPARTMENT_DOOR";
		if (available.IsEmpty())
			return null;
		float firstDistance = float.MAX;
		float secondDistance = float.MAX;
		AICAI_BoardingCandidate first, second;
		foreach (int door : available)
		{
			vector waiting;
			string result;
			bool resolved = ResolveWaiting(member, door, waiting, result);
			float distance = vector.DistanceXZ(actor.GetOrigin(), waiting);
			PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_APPROACH position=%2 seat=%3 door=%4 result=%5 point=%6 metres=%7",
				m_Operation, position, AICF_VehiclePreset.SeatKey(seat), door, result, waiting, distance);
			if (!resolved)
				continue;
			if (distance < firstDistance)
			{
				second = first;
				secondDistance = firstDistance;
				first = new AICAI_BoardingCandidate(seat, door, waiting);
				firstDistance = distance;
			}
			else if (distance < secondDistance && first.GetDoor() != door)
			{
				second = new AICAI_BoardingCandidate(seat, door, waiting);
				secondDistance = distance;
			}
		}
		reason = "NO_ANIMATED_APPROACH_FOR";
		if (!first)
			return null;
		member.Doors.Insert(first);
		if (second)
			member.Doors.Insert(second);
		return member;
	}

	protected bool ResolveWaiting(AICAI_ConflictBoardingMember member, int doorIndex, out vector waiting, out string reason)
	{
		waiting = member.Actor.GetOrigin();
		BaseCompartmentSlot seat = member.Seat;
		CompartmentDoorInfo info = seat.GetManager().GetDoorInfo(doorIndex);
		reason = "DOOR_UNAVAILABLE";
		if (!info || !seat.IsAvailableFromDoor(doorIndex))
			return false;
		reason = "DOOR_TELEPORT_ONLY";
		if (info.UseTeleportForGetIn())
			return false;
		reason = "DOOR_ENTRY_UNDEFINED";
		PointInfo entry = info.GetAIEntryPointInfo();
		if (!entry)
			entry = info.GetEntryPointInfo();
		if (!entry)
			return false;
		vector transform[4];
		entry.GetWorldTransform(transform);
		vector at = transform[3];
		reason = "DOOR_ENTRY_INVALID";
		if (!AICAI_MovementRequest.IsFinitePosition(at))
			return false;
		waiting = at;
		reason = "DOOR_ENTRY_OFF_GROUND";
		if (Math.AbsFloat(at[1] - m_World.GetSurfaceY(at[0], at[2])) > 0.6)
			return false;
		vector outward = at - m_Vehicle.GetOrigin();
		outward[1] = 0;
		reason = "DOOR_ENTRY_DIRECTION_INVALID";
		if (outward.LengthSq() < 0.1)
			return false;
		outward.Normalize();
		vector lateral = Vector(outward[2], 0, -outward[0]);
		float preferredSide = (member.Position - 1) * 1.2;
		array<float> offsets = {2.0, 2.4, 1.6};
		array<float> otherSides = {0, 0.6, -0.6, 1.2, -1.2};
		array<float> sides = {preferredSide};
		foreach (float sideOffset : otherSides)
		{
			if (sideOffset != preferredSide)
				sides.Insert(sideOffset);
		}
		NavmeshWorldComponent mesh = member.Pathfinding.GetNavmeshComponent();
		reason = "";
		foreach (float offset : offsets)
		{
			foreach (float side : sides)
			{
				waiting = at + outward * offset + lateral * side;
				waiting[1] = m_World.GetSurfaceY(waiting[0], waiting[2]);
				string refusal = WaitingRefusal(member, mesh, waiting);
				if (refusal.IsEmpty())
				{
					reason = "WAIT_READY";
					return true;
				}
				if (!reason.Contains(refusal))
					reason += "|" + refusal;
			}
		}
		return false;
	}

	protected string WaitingRefusal(AICAI_ConflictBoardingMember member, NavmeshWorldComponent mesh, vector waiting)
	{
		if (!AICAI_MovementRequest.IsFinitePosition(waiting))
			return "WAIT_POINT_INVALID";
		if (vector.DistanceXZ(member.Actor.GetOrigin(), waiting) > MAX_APPROACH_METRES)
			return "WAIT_RANGE";
		if (!mesh || !mesh.IsTileLoaded(waiting))
			return "WAIT_TILE_UNLOADED";
		if (!mesh.IsTileValid(waiting))
			return "WAIT_TILE_INVALID";
		vector projected;
		if (!member.Pathfinding.GetClosestPositionOnNavmesh(waiting, "1 2 1", projected) || !AICAI_MovementRequest.IsFinitePosition(projected))
			return "WAIT_PROJECTION_MISSING";
		if (vector.Distance(waiting, projected) > MAX_WAIT_PROJECTION_METRES)
			return "WAIT_PROJECTION_TOO_FAR";
		return "";
	}

	protected bool OpenOrders(out string reason)
	{
		array<ChimeraCharacter> actors = {};
		foreach (AICAI_ConflictBoardingMember member : m_Members)
			actors.Insert(member.Actor);
		reason = "IN_PLACE_PERMIT_REFUSED";
		m_Permit = AICAI_ScenarioGroupLocomotion.Register(m_Group, m_Epoch, m_Generation, actors, this);
		if (!m_Permit)
			return false;
		m_Orders = new AICAI_OrderController();
		m_Book = new AICAI_BoardingReservations();
		m_Issuer = m_Orders.ScenarioIssuer();
		foreach (AICAI_ConflictBoardingMember controlled : m_Members)
		{
			reason = "ATTACH_005_REFUSED";
			if (m_Orders.Attach(controlled.Actor, m_Permit) != AICAI_OrderRequestResult.Accepted)
				return false;
			controlled.Controller = new AICAI_BoardingController(m_Orders, m_Book);
		}
		reason = string.Empty;
		return true;
	}

	void Start()
	{
		m_Started = true;
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_CLAIMED groupRpl=%2 vehicleRpl=%3 preset=%4 tripDeadline=%5 phaseDeadline=%6",
			m_Operation, m_GroupRpl.AsString(), m_VehicleRpl.AsString(), m_PresetRevision, m_TripDeadlineMs, m_PhaseDeadlineMs);
		GetGame().GetCallqueue().CallLater(Update, UPDATE_MS, true);
	}

	protected void Fail(string reason)
	{
		if (!m_Failure.IsEmpty())
			return;
		m_Failure = reason;
		ReleaseInputs();
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_FAILED reason=%2 seated=%3 reservations=%4",
			m_Operation, reason, m_OnSeat, m_Book.Count());
	}

	protected void Update()
	{
		if (m_Closed || m_OnSeat >= m_Members.Count())
			return;
		if (!Current() || Expired())
		{
			Fail("AICAI_009_CONTEXT_OR_DEADLINE");
			return;
		}
		m_Orders.Update();
		AICAI_ConflictBoardingMember member = m_Members[m_OnSeat];
		if (!member.LastOrder)
		{
			int order = member.Position + 1;
			AICAI_BoardingBeginResult begun = member.Controller.Begin(order, m_Issuer, member.Actor, m_Vehicle,
				member.Seat.GetType(), member.Doors, m_Deadline);
			if (begun != AICAI_BoardingBeginResult.Accepted)
			{
				Fail("AICAI_009_BEGIN_" + typename.EnumToString(AICAI_BoardingBeginResult, begun));
				return;
			}
			member.LastOrder = order;
			PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_ISSUED position=%2 seat=%3 door=%4 deadline=%5",
				m_Operation, member.Position, AICF_VehiclePreset.SeatKey(member.Seat), member.Doors[0].GetDoor(), m_Deadline);
		}
		member.Controller.Update();
		AICAI_BoardingSnapshot state = member.Controller.Read(member.LastOrder);
		if (!state || state.GetDeadline() != m_Deadline)
		{
			Fail("AICAI_009_SNAPSHOT_CHANGED");
			return;
		}
		if (!state.IsTerminal())
		{
			Deliver(member, state);
			return;
		}
		if (state.GetPhase() != AICAI_BoardingPhase.Succeeded || !state.ObservedAnimation()
			|| state.GetEntryRequests() <= 0 || state.GetActualVehicleId() != m_VehicleId
			|| state.GetActualManagerId() != member.Seat.GetCompartmentMgrID()
			|| state.GetActualSeatId() != member.Seat.GetCompartmentSlotID() || member.Seat.GetOccupant() != member.Actor)
		{
			Fail("AICAI_009_SEAT_" + typename.EnumToString(AICAI_BoardingReason, state.GetReason()));
			return;
		}
		member.Seated = state;
		m_OnSeat++;
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_SEATED position=%2 actor=%3 seat=%4 animated=1 requests=%5",
			m_Operation, member.Position, member.Actor.GetID(), AICF_VehiclePreset.SeatKey(member.Seat), state.GetEntryRequests());
	}

	protected void Deliver(AICAI_ConflictBoardingMember member, AICAI_BoardingSnapshot state)
	{
		AICAI_BoardingRoute route = member.Controller.ReadRoute(member.LastOrder);
		if (!route || !route.GetAttempt())
			return;
		AICAI_FootRouteAttempt attempt = route.GetAttempt();
		if (attempt.GetDeadline() != m_Deadline || route.GetOrderId() != member.LastOrder)
		{
			member.Controller.Reject(route);
			return;
		}
		array<vector> points = {attempt.GetStart(), attempt.GetDestination()};
		bool delivered = member.Controller.Complete(route, points);
		if (!delivered && state.GetPhase() == AICAI_BoardingPhase.ToWaitingPoint && state.GetChildOrder() == route.GetChildOrder())
			delivered = AICAI_DeliverNorthWaitingRoute(member, route, points);
		if (!delivered && AICAI_ConflictFootRoute.Build(member.Actor, member.Pathfinding, attempt.GetDestination(), points, 1.2))
		{
			if (vector.Distance(points[points.Count() - 1], attempt.GetDestination()) > 0.02)
				points.Insert(attempt.GetDestination());
			delivered = member.Controller.Complete(route, points);
		}
		if (!delivered)
			member.Controller.Reject(route);
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_ROUTE position=%2 child=%3 attempt=%4 delivered=%5 from=%6 to=%7",
			m_Operation, member.Position, route.GetChildOrder(), attempt.GetNumber(), delivered, attempt.GetStart(), attempt.GetDestination());
	}

	protected bool AICAI_DeliverNorthWaitingRoute(AICAI_ConflictBoardingMember member, AICAI_BoardingRoute route, array<vector> points)
	{
		string enabled;
		if (!System.GetCLIParam("aicfOwnNorthBoardingNav", enabled) || enabled != "on"
			|| !AICAI_ConflictRoadCalibration.Enabled() || !m_Lease || m_Lease.GetPrefab() != BTR || !m_Vehicle)
			return false;
		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(m_Group.GetFaction());
		vector pad = m_Vehicle.GetOrigin();
		if (!faction || faction.GetFactionKey() != "USSR" || !AICAI_ConflictRoadCalibration.MatchesTrip(m_Trip, m_Assignment, m_Slot, faction)
			|| vector.DistanceXZ(pad, AICAI_ConflictRoadCalibration.SITE) > AICAI_ConflictRoadCalibration.SITE_RADIUS
			|| vector.DistanceXZ(route.GetTarget(), pad) > 10 || !AICAI_ConflictRoadCalibration.MatchesMeasuredRoad(pad))
			return false;
		string evidence;
		vector actual = member.Actor.GetOrigin();
		bool built = AICAI_ConflictNorthBoardingRoute.Build(member.Actor, member.Pathfinding, route.GetAttempt(), points, evidence);
		bool delivered = built && Current() && !Expired() && member.Controller.Complete(route, points);
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_NORTH_NAV position=%2 child=%3 actual=%4 target=%5 deadline=%6 delivered=%7 evidence=%8",
			m_Operation, member.Position, route.GetChildOrder(), actual, route.GetTarget(), route.GetAttempt().GetDeadline(), delivered, evidence);
		return delivered;
	}

	AICF_TripOutcome ReadOutcome(AICF_VehicleBoardingState state, AICF_VehicleWatchdog watchdog, string causationId)
	{
		if (!m_Failure.IsEmpty())
			return AICF_TripOutcome.FallbackToFoot(m_Failure, causationId);
		if (!state || !watchdog || !Current() || Expired())
			return AICF_TripOutcome.FallbackToFoot("AICAI_009_CONTEXT_OR_DEADLINE", causationId);
		if (m_OnSeat != COUNT)
			return AICF_TripOutcome.Wait("AICAI_009_BOARDING", causationId);
		if (!ExactSettled(watchdog) || m_Book.Count() != 0 || !state.GetTokens() || state.GetTokens().Count() != 0)
			return AICF_TripOutcome.FallbackToFoot("AICAI_009_FINAL_SEAT_OR_RESERVATION_CHANGED", causationId);
		if (state.ObserveSettled(COUNT, COUNT, true) < 2)
			return AICF_TripOutcome.Wait("AICAI_009_CONFIRM_NATIVE_SEATS", causationId);
		PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_PROOF vehicle=%2 animated=%3 exact=%4 reservations=0 nativeTokens=0",
			m_Operation, m_VehicleRpl.AsString(), COUNT, COUNT);
		// This outcome certifies the exact physical preset, irrespective of its action producer.
		// The native controller owns the transition and 011 independently recaptures every seat.
		return AICF_TripOutcome.StartMovement("PRESET_EXACT_OCCUPANTS_CONFIRMED", causationId);
	}

	protected bool ExactSettled(AICF_VehicleWatchdog watchdog)
	{
		array<BaseCompartmentSlot> liveSeats = {};
		AICF_VehiclePreset.Collect(m_Vehicle, liveSeats);
		string reason;
		AICF_VehiclePreset preset = m_Trip.GetVehiclePreset();
		if (!m_PilotSeat || m_PilotSeat.GetType() != ECompartmentType.PILOT || !preset
			|| !preset.ValidateRoster(m_Slot, liveSeats, reason) || liveSeats.Count() != m_SeatTopology.Count())
			return false;
		foreach (int index, BaseCompartmentSlot seat : liveSeats)
		{
			if (!seat || seat != m_SeatTopology[index] || seat.IsReserved() || (preset.m_aMembers[index] < 0 && seat.GetOccupant()))
				return false;
		}
		foreach (AICAI_ConflictBoardingMember member : m_Members)
		{
			CompartmentAccessComponent access = member.Actor.GetCompartmentAccessComponent();
			if (!member.Seated || member.Seat.GetOccupant() != member.Actor || !access || access.GetCompartment() != member.Seat
				|| access.IsSwitchingSeatsAnim() || !watchdog.IsMemberSettledInVehicle(member.Actor, m_Vehicle)
				|| m_Orders.HasDifferentOrder(member.Actor, 0) || AICAI_MovementController.IsReservedFor(member.Actor)
				|| AICAI_MovementController.FindOwnedAdapter(member.Actor)
				|| (member.Seat == m_PilotSeat && m_Vehicle.GetPilot() != member.Actor))
				return false;
		}
		return true;
	}

	void Close(string reason)
	{
		if (m_Closed)
			return;
		m_Closed = true;
		ReleaseInputs();
		if (s_Active.Get(m_Operation) == this)
			s_Active.Remove(m_Operation);
		if (m_Started)
		{
			PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_RELEASED reason=%2 reservations=%3",
				m_Operation, reason, m_Book.Count());
		}
		m_Members.Clear();
	}

	protected void ReleaseInputs()
	{
		if (m_InputsReleased)
			return;
		m_InputsReleased = true;
		if (GetGame())
			GetGame().GetCallqueue().Remove(Update);
		foreach (AICAI_ConflictBoardingMember member : m_Members)
		{
			if (member.Controller)
				member.Controller.Shutdown();
		}
		if (m_Orders)
			m_Orders.Shutdown();
		if (m_Book)
			m_Book.Shutdown();
		if (m_Permit)
			AICAI_ScenarioGroupLocomotion.Release(m_Group, m_Epoch, m_Generation, m_Permit);
		m_Permit = null;
	}
}
