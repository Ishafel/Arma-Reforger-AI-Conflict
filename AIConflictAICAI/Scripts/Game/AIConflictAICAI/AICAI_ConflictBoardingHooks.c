modded class AICF_MatchController
{
	bool AICAI_StockBoardingOwnsLease(AICF_TransportTrip trip, AICF_VehicleLease lease)
	{
		if (!trip || !lease || !m_VehicleCoordinator)
			return false;
		AICF_FleetRegistry registry = m_VehicleCoordinator.GetAIQuotaFleetRegistry();
		AICF_FactionFleet fleet;
		if (registry)
			fleet = registry.FindFleet(trip.GetFactionKey());
		return fleet && fleet.OwnsVehicleLease(lease) && fleet.FindLeaseForSlot(trip.GetSlotId(), trip.GetGroupGeneration()) == lease;
	}

	override protected void Stop(bool cleanupEntities)
	{
		AICAI_ConflictBoardingBridge.StopMatch(this);
		super.Stop(cleanupEntities);
	}
}

modded class AICF_VehicleSlotView
{
	override bool HasExecutableVehicleTask()
	{
		return super.HasExecutableVehicleTask() || (GetPhase() == "BOARDING"
			&& AICAI_ConflictBoardingBridge.HasLiveWork(GetOperationId()));
	}
}

modded class AICF_VehicleBoardingFlow
{
	override AICF_TripOutcome Begin(AICF_TransportTrip trip, string causationId)
	{
		AICAI_ConflictBoardingBridge previous = AICAI_ConflictBoardingBridge.Find(trip);
		if (previous)
			return AICF_TripOutcome.Wait("AICAI_009_ALREADY_BEGUN", causationId);
		if (!AICAI_ConflictBoardingBridge.Enabled() || !trip || !trip.GetVehiclePreset() || trip.GetSlotId() != 0)
			return super.Begin(trip, causationId);

		SCR_AIGroup group;
		AICF_VehicleLease lease;
		Vehicle vehicle;
		AICF_VehicleBoardingState state;
		string reason;
		if (!ResolveContext(trip, causationId, group, lease, vehicle, state, reason) || !InspectVehicleHealth(vehicle, reason))
			return super.Begin(trip, causationId);
		int now = System.GetTickCount();
		int deadline = Math.Min(trip.GetAbsoluteDeadlineMs(), now + 3 * m_Config.GetBoardingTimeoutMs());
		AICAI_ConflictBoardingBridge bridge = AICAI_ConflictBoardingBridge.Claim(trip, lease, group, state, deadline, reason);
		if (!bridge)
		{
			PrintFormat("AICAI_CONFLICT_BOARDING operation=%1 stage=009_DECLINED reason=%2 owner=NATIVE",
				trip.GetOperationId(), reason);
			return super.Begin(trip, causationId);
		}
		state.Begin(now, deadline, 1, 0, trip.GetAbsoluteDeadlineMs());
		m_Watchdog.ResetGroupVehicleActions(group);
		bridge.Start();
		return AICF_TripOutcome.Wait("AICAI_009_BOARDING", causationId);
	}

	override AICF_TripOutcome Tick(AICF_TransportTrip trip, string causationId)
	{
		AICAI_ConflictBoardingBridge bridge = AICAI_ConflictBoardingBridge.Find(trip);
		if (!bridge)
			return super.Tick(trip, causationId);
		return bridge.ReadOutcome(trip.GetBoardingState(), m_Watchdog, causationId);
	}

	override void Exit(AICF_TransportTrip trip, string reason)
	{
		AICAI_ConflictBoardingBridge bridge = AICAI_ConflictBoardingBridge.Find(trip);
		if (bridge)
			bridge.Close(reason);
		super.Exit(trip, reason);
	}
}
