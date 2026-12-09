class AICAI_ConflictFaultRoadBinding : Managed
{
	ref AICAI_ConflictTransportEntry Entry;
	ref AICF_TransportTrip Trip;
	ref AICF_VehicleLease Lease;
	ref AICF_FactionFleet Fleet;
	ref AICAI_MixedRoadTravel RoadTravel;
	ref AICAI_VehicleDriveScope Scope;
	ref array<ChimeraCharacter> Crew = {};
	Vehicle VehicleEntity;
	AICF_GroupSlot Slot;
	SCR_CampaignFaction OwningFaction;
	SCR_CampaignMilitaryBaseComponent Target;
	RplId VehicleRpl;
	EntityID VehicleId;
	string Operation, Lifecycle;
	int TripGeneration, LeaseGeneration, VehicleGeneration, DeadlineMs;
	vector Start;
}

class AICAI_ConflictFaultRoad : AICAI_ConflictFaultProbe
{
	protected ref AICAI_ConflictFaultRoadBinding m_Binding;
	protected ref AICAI_MixedRoadResult m_RoadAtFault;
	protected bool m_DamageObserved;
	protected int m_FinalWrites;
	protected float m_PhysicalAdvance;

	void Started(AICAI_ConflictFaultRoadBinding candidate)
	{
		if (!candidate || m_ArmedAt || !Scope(candidate.Slot, candidate.OwningFaction, candidate.Target)
			|| m_Match.AICAI_FaultNativeTrip(candidate.Slot) != candidate.Trip)
			return;
		m_Binding = candidate;
	}

	void InMotion(AICAI_ConflictTransportEntry entry)
	{
		if (!m_Binding || m_ArmedAt || entry != m_Binding.Entry || !entry.AICAI_FaultRoadCurrent(m_Binding))
			return;
		AICAI_MixedRoadResult state = m_Binding.RoadTravel.Read();
		float displaced = vector.DistanceXZ(m_Binding.Start, m_Binding.VehicleEntity.GetOrigin());
		if (!state || !state.Drive || state.State != AICAI_MixedRoadState.Driving
			|| state.Drive.WriteCount <= 0 || state.Progress < 1 || displaced < 1)
			return;
		if (!Arm(m_Binding.Slot, m_Binding.OwningFaction, m_Binding.Target))
			return;
		m_RoadAtFault = state;
		m_PhysicalAdvance = displaced;
		PrintFormat("%1 stage=roadArmed operation=%2 trip=%3 lease=%4 vehicleGeneration=%5 vehicleRpl=%6 deadlineTick=%7 lifecycle=%8",
			Prefix(), m_Binding.Operation, m_Binding.TripGeneration, m_Binding.LeaseGeneration, m_Binding.VehicleGeneration,
			m_Binding.VehicleRpl.AsString(), m_Binding.DeadlineMs, m_Binding.Lifecycle);
		PrintFormat("%1 stage=roadMotion physicalMetres=%2 driveProgress=%3 roadId=%4 roadGeneration=%5 roadEdge=%6 deadlineWorld=%7 writes=%8",
			Prefix(), displaced, state.Progress, state.Id, state.Generation, state.Edge, state.Deadline, state.Drive.WriteCount);
		GetGame().GetCallqueue().CallLater(ApplyDamage, 0);
	}

	protected bool HasNearbyPlayer(vector vehicleAt)
	{
		PlayerManager players = GetGame().GetPlayerManager();
		if (!players)
			return true;
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			IEntity body = players.GetPlayerControlledEntity(id);
			if (body && !body.IsDeleted() && vector.DistanceXZ(body.GetOrigin(), vehicleAt) < 40)
				return true;
		}
		return false;
	}

	protected void ApplyDamage()
	{
		if (m_Closed)
			return;
		if (!SameGroup() || m_Match.AICAI_FaultNativeTrip(m_Slot) != m_Binding.Trip || !m_Binding.Entry.AICAI_FaultRoadCurrent(m_Binding)
			|| m_Slot.GetStrategicAssignmentRevision() != m_PreviousRevision || System.GetTickCount() >= m_Binding.DeadlineMs)
		{
			Finish(false, "ROAD_IDENTITY_CHANGED_BEFORE_FAULT");
			return;
		}
		Vehicle vehicle = m_Binding.VehicleEntity;
		AICAI_MixedRoadResult current = m_Binding.RoadTravel.Read();
		if (!current || current.State != AICAI_MixedRoadState.Driving || current.Id != m_RoadAtFault.Id
			|| current.Generation != m_RoadAtFault.Generation || current.Deadline != m_RoadAtFault.Deadline
			|| vector.DistanceXZ(m_Binding.Start, vehicle.GetOrigin()) < 1)
		{
			Finish(false, "ROAD_STOPPED_BEFORE_FAULT");
			return;
		}
		SCR_VehicleDamageManagerComponent damageManager = SCR_VehicleDamageManagerComponent.Cast(SCR_DamageManagerComponent.GetDamageManager(vehicle));
		HitZone root;
		if (damageManager)
			root = damageManager.GetDefaultHitZone();
		if (!root || root.IsProxy() || root.GetHealth() <= 0 || root.GetMaxHealth() <= 0 || HasNearbyPlayer(vehicle.GetOrigin()))
		{
			Finish(false, "ROAD_DAMAGE_TARGET_INELIGIBLE");
			return;
		}
		float before = root.GetHealth();
		vector contact[3];
		contact[0] = vehicle.GetOrigin();
		contact[1] = "0 1 0";
		contact[2] = "0 -1 0";
		BaseDamageContext damage = new SCR_DamageContext(EDamageType.TRUE, root.GetMaxHealth() * 2, contact,
			vehicle, root, Instigator.CreateInstigatorGM(), null, -1, -1);
		m_InjectedAt = System.GetTickCount();
		PrintFormat("%1 stage=damageRequested operation=%2 vehicleRpl=%3 rootBefore=%4 at=%5 fault=TRUE_ROOT_DAMAGE",
			Prefix(), m_Binding.Operation, m_Binding.VehicleRpl.AsString(), before, m_InjectedAt);
		damageManager.HandleDamage(damage);
	}

	protected bool VehicleWasLost()
	{
		Vehicle vehicle = m_Binding.VehicleEntity;
		if (!vehicle || vehicle.IsDeleted())
			return true;
		SCR_AIVehicleUsageComponent usage = SCR_AIVehicleUsageComponent.Cast(vehicle.FindComponent(SCR_AIVehicleUsageComponent));
		return usage && usage.GetDamageState() == EDamageState.DESTROYED;
	}

	protected bool SeatsReleased()
	{
		Vehicle vehicle = m_Binding.VehicleEntity;
		if (vehicle && !vehicle.IsDeleted())
		{
			array<BaseCompartmentSlot> seats = {};
			AICF_VehiclePreset.Collect(vehicle, seats);
			if (seats.IsEmpty())
				return false;
			foreach (BaseCompartmentSlot seat : seats)
			{
				if (!seat || seat.GetOccupant() || seat.IsReserved())
					return false;
			}
		}
		foreach (ChimeraCharacter actor : m_Binding.Crew)
		{
			if (!actor || actor.IsDeleted())
				continue;
			IEntity carrier = CompartmentAccessComponent.GetVehicleIn(actor);
			if (carrier && carrier.GetID() == m_Binding.VehicleId)
				return false;
		}
		AICF_VehicleBoardingState boarding = m_Binding.Trip.GetBoardingState();
		return boarding && boarding.AreExitEffectsApplied() && boarding.GetTokens() && boarding.GetTokens().Count() == 0;
	}

	protected bool OldDriveReleased()
	{
		return m_Binding.Entry.AICAI_FaultRoadReleased(m_Binding) && !m_Binding.RoadTravel.IsActive()
			&& !m_Binding.Scope.OwnsVehicle() && !m_Binding.Scope.OwnsPilot();
	}

	protected bool OldLeaseReleased()
	{
		return m_Binding.Trip.GetLease() != m_Binding.Lease && !m_Binding.Fleet.OwnsVehicleLease(m_Binding.Lease);
	}

	override protected void CheckResult(int now)
	{
		if (!m_InjectedAt)
			return;
		if (!m_DamageObserved && VehicleWasLost())
		{
			m_DamageObserved = true;
			PrintFormat("%1 stage=vehicleLost operation=%2 vehicleRpl=%3 originalDeadline=%4", Prefix(),
				m_Binding.Operation, m_Binding.VehicleRpl.AsString(), m_Binding.DeadlineMs);
		}
		if (m_ReplayedAt)
		{
			AICAI_MixedRoadResult readback = m_Binding.RoadTravel.Read();
			if (!readback || !readback.Drive || readback.Drive.WriteCount != m_FinalWrites
				|| !OldDriveReleased() || !OldLeaseReleased() || !SeatsReleased()
				|| m_Slot.GetStrategicAssignmentRevision() != m_NextRevision
				|| m_StrategicDecisions + m_NativeReplacements != 1)
			{
				Finish(false, "ROAD_REPLAY_AFFECTED_CURRENT_ASSIGNMENT");
				return;
			}
			if (now - m_ReplayedAt >= QUIET_MS)
				Finish(true, "ROAD_VEHICLE_LOST");
			return;
		}
		if (m_StrategicDecisions + m_NativeReplacements > 1)
		{
			Finish(false, "EXTRA_NATIVE_DECISION");
			return;
		}
		if (!m_DamageObserved || !m_Binding.Trip.IsTerminal())
			return;
		string reason = m_Binding.Trip.GetTerminalReason();
		if (reason != "VEHICLE_DESTROYED" && reason != "TRANSIT_VEHICLE_DESTROYED"
			&& reason != "VEHICLE_LOST" && reason != "TRANSIT_VEHICLE_LOST")
		{
			PrintFormat("%1 stage=unexpectedTerminal operation=%2 actual=%3", Prefix(), m_Binding.Operation, reason);
			Finish(false, "UNEXPECTED_ROAD_TERMINAL");
			return;
		}
		if (m_NextRevision <= m_PreviousRevision || !m_NewWaypointSeen || !OldDriveReleased()
			|| !OldLeaseReleased() || !SeatsReleased())
			return;
		AICAI_MixedRoadResult beforeReplay = m_Binding.RoadTravel.Read();
		if (!beforeReplay || !beforeReplay.Drive || beforeReplay.Deadline != m_RoadAtFault.Deadline
			|| m_Binding.Trip.GetAbsoluteDeadlineMs() != m_Binding.DeadlineMs)
		{
			Finish(false, "OLD_ROAD_DEADLINE_CHANGED");
			return;
		}
		m_FinalWrites = beforeReplay.Drive.WriteCount;
		// Replay the actual scheduled callback and an update addressed to its exact old edge.
		bool callbackIgnored = m_Binding.Entry.AICAI_FaultReplayRoadTick(m_Binding);
		bool edgeAccepted = m_Binding.RoadTravel.MarkClosed(m_RoadAtFault.Id, m_RoadAtFault.Generation, m_RoadAtFault.Edge);
		bool cancelAccepted = m_Binding.RoadTravel.Cancel(m_RoadAtFault.Id);
		PrintFormat("%1 stage=roadTerminal operation=%2 reason=%3 driveReleased=1 leaseReleased=1 seatsReleased=1 nativeRevision=%4",
			Prefix(), m_Binding.Operation, reason, m_NextRevision);
		PrintFormat("%1 stage=roadReplay actualTickIgnored=%2 lateEdgeAccepted=%3 lateCancelAccepted=%4 writes=%5 travelled=%6",
			Prefix(), callbackIgnored, edgeAccepted, cancelAccepted, m_FinalWrites, m_PhysicalAdvance);
		if (!callbackIgnored || edgeAccepted || cancelAccepted)
		{
			Finish(false, "OLD_ROAD_MESSAGE_ACCEPTED");
			return;
		}
		m_ReplayedAt = now;
	}

	override protected void DropEvidenceReferences()
	{
		GetGame().GetCallqueue().Remove(ApplyDamage);
		m_Binding = null;
		m_RoadAtFault = null;
	}
}

modded class AICAI_ConflictTransportEntry
{
	override protected bool StartRoad()
	{
		bool started = super.StartRoad();
		AICAI_ConflictFaultRoad probe = AICAI_ConflictFaultRoad.Cast(AICAI_ConflictFaultProbe.Current());
		if (started && probe)
			probe.Started(AICAI_FaultRoadBinding());
		return started;
	}

	override protected void DriveTick()
	{
		super.DriveTick();
		AICAI_ConflictFaultRoad probe = AICAI_ConflictFaultRoad.Cast(AICAI_ConflictFaultProbe.Current());
		if (probe)
			probe.InMotion(this);
	}

	protected AICAI_ConflictFaultRoadBinding AICAI_FaultRoadBinding()
	{
		if (!m_Running || m_Closed || !m_DriveScope || !m_Road || !m_Vehicle || !ExactSeats())
			return null;
		AICAI_ConflictFaultRoadBinding result = new AICAI_ConflictFaultRoadBinding();
		result.Entry = this;
		result.Trip = m_Trip;
		result.Lease = m_Lease;
		result.Fleet = m_Fleet;
		result.RoadTravel = m_Road;
		result.Scope = m_DriveScope;
		result.VehicleEntity = m_Vehicle;
		result.Slot = m_Slot;
		result.OwningFaction = SCR_CampaignFaction.Cast(m_Group.GetFaction());
		result.Target = m_Target;
		result.VehicleRpl = m_VehicleRpl;
		result.VehicleId = m_VehicleId;
		result.Operation = m_Operation;
		result.Lifecycle = m_Lifecycle;
		result.TripGeneration = m_TripGeneration;
		result.LeaseGeneration = m_LeaseGeneration;
		result.VehicleGeneration = m_VehicleGeneration;
		result.DeadlineMs = m_OriginalDeadline;
		result.Start = m_Vehicle.GetOrigin();
		foreach (AICAI_ConflictTransportOccupant occupant : m_Occupants)
			result.Crew.Insert(occupant.Bot);
		return result;
	}

	bool AICAI_FaultRoadCurrent(AICAI_ConflictFaultRoadBinding binding)
	{
		if (!binding || binding.Entry != this || binding.Trip != m_Trip || binding.Lease != m_Lease || binding.RoadTravel != m_Road)
			return false;
		bool sameVehicle = binding.Scope == m_DriveScope && binding.VehicleEntity == m_Vehicle && binding.VehicleRpl == m_VehicleRpl;
		bool sameTrip = binding.Operation == m_Operation && binding.DeadlineMs == m_OriginalDeadline;
		if (!sameVehicle || !sameTrip || !m_Running || m_Closed || !m_Failure.IsEmpty())
			return false;
		return m_Trip.GetPhase() == AICF_ETransportTripPhase.TRANSIT && s_RoadOwners.Get(m_VehicleId) == this
			&& TripAssetCurrent() && ExactSeats() && NativeRoadInactive() && VehicleFailure().IsEmpty()
			&& m_DriveScope.OwnsVehicle() && m_DriveScope.OwnsPilot() && m_Road.IsActive();
	}

	bool AICAI_FaultRoadReleased(AICAI_ConflictFaultRoadBinding binding)
	{
		return binding && binding.Entry == this && binding.VehicleId == m_VehicleId && binding.RoadTravel == m_Road
			&& m_Closed && !m_Running && !m_DriveScope && s_RoadOwners.Get(m_VehicleId) != this;
	}

	bool AICAI_FaultReplayRoadTick(AICAI_ConflictFaultRoadBinding binding)
	{
		if (!AICAI_FaultRoadReleased(binding))
			return false;
		AICAI_MixedRoadResult old = m_Road.Read();
		DriveTick();
		AICAI_MixedRoadResult after = m_Road.Read();
		return old && old.Drive && after && after.Drive && old.Drive.WriteCount == after.Drive.WriteCount
			&& old.State == after.State && old.Generation == after.Generation && AICAI_FaultRoadReleased(binding);
	}
}
