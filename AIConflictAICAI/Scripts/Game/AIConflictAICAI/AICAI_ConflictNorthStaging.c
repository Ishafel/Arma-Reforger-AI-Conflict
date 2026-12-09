modded class AICF_VehicleAcquisitionFlow
{
	// Observed pilot origin at the first accepted 009 route in Stock live-7.
	protected static const vector AICAI_NORTH_STAGING_WITNESS = "1180.12 0.934791 3264.54";

	override protected vector ResolveStagingPosition(SCR_AIGroup group, vector spawnPosition)
	{
		string enabled, vehicle;
		if (!System.GetCLIParam("aicfOwnNorthStagingWitness", enabled) || enabled != "on"
			|| !AICAI_ConflictRoadCalibration.Enabled() || !AICAI_ConflictBoardingBridge.Enabled()
			|| !System.GetCLIParam("aicfOwnInitialVehicle", vehicle) || vehicle != "btr"
			|| !AICF_VehicleBoardingMutationFence.IsAuthoritativeReplicatedEntity(group))
			return super.ResolveStagingPosition(group, spawnPosition);
		SCR_CampaignFaction faction = SCR_CampaignFaction.Cast(group.GetFaction());
		AICF_MatchController match = AICF_MatchController.GetActiveController();
		if (!match || !faction || faction.GetFactionKey() != "USSR")
			return super.ResolveStagingPosition(group, spawnPosition);
		AICF_GroupSlot slot = match.AICAI_RoadCalibrationSlot(group, faction);
		AICF_TransportTrip trip = match.AICAI_RoadCalibrationTrip(slot);
		if (!trip || trip.GetPhase() != AICF_ETransportTripPhase.WAITING_FOR_SITE
			|| !AICAI_ConflictRoadCalibration.MatchesTrip(trip, trip.GetAssignment(), slot, faction))
			return super.ResolveStagingPosition(group, spawnPosition);

		vector nativePosition = super.ResolveStagingPosition(group, spawnPosition);
		vector projected;
		string reason;
		bool selected = AICAI_NorthStagingProject(group, spawnPosition, projected, reason);
		PrintFormat("AICAI_CONFLICT_NORTH_STAGING trip=%1 group=%2 generation=%3 revision=%4 pad=%5 native=%6 projected=%7 selected=%8 reason=%9",
			trip.GetOperationId(), group.GetID(), slot.GetSpawnGeneration(), slot.GetStrategicAssignmentRevision(), spawnPosition,
			nativePosition, projected, selected, reason);
		if (selected)
			return projected;
		return nativePosition;
	}

	protected bool AICAI_NorthStagingProject(SCR_AIGroup group, vector spawnPosition, out vector projected, out string reason)
	{
		vector measuredPad = AICAI_ConflictRoadCalibration.SITE;
		reason = "PAD_MISMATCH";
		if (!AICAI_MovementRequest.IsFinitePosition(spawnPosition)
			|| vector.DistanceXZ(spawnPosition, measuredPad) > AICAI_ConflictRoadCalibration.SITE_RADIUS
			|| Math.AbsFloat(spawnPosition[1] - measuredPad[1]) > 1
			|| !AICAI_ConflictRoadCalibration.MatchesMeasuredRoad(spawnPosition))
			return false;
		BaseWorld world = group.GetWorld();
		AIPathfindingComponent pathfinding = AIPathfindingComponent.Cast(group.FindComponent(AIPathfindingComponent));
		reason = "NAVMESH_UNAVAILABLE";
		if (!world || !pathfinding || !pathfinding.GetNavmeshComponent() || !m_Config)
			return false;
		vector witness = AICAI_NORTH_STAGING_WITNESS;
		witness[1] = world.GetSurfaceY(witness[0], witness[2]);
		reason = "STAGING_TILE_UNAVAILABLE";
		if (!pathfinding.GetNavmeshComponent().IsTileLoaded(witness))
			return false;
		reason = "STAGING_PROJECTION_UNAVAILABLE";
		if (!pathfinding.GetClosestPositionOnNavmesh(witness, "1 1 1", projected)
			|| !AICAI_MovementRequest.IsFinitePosition(projected) || vector.DistanceXZ(witness, projected) > 0.5
			|| Math.AbsFloat(witness[1] - projected[1]) > 1)
			return false;
		float rallyRadius = m_Config.GetSpawnStagingRadiusMeters();
		float distance = vector.DistanceXZ(spawnPosition, projected);
		reason = "STAGING_CLEARANCE_REFUSED";
		if (rallyRadius <= 0 || distance < rallyRadius + SPAWN_PAD_CLEARANCE_RADIUS_METERS + STAGING_TO_PAD_MARGIN_METERS
			|| distance + rallyRadius > SPAWN_BOARDING_ENVELOPE_RADIUS_METERS)
			return false;
		reason = "PROJECTED_ROUTE_WITNESS";
		return true;
	}
}
