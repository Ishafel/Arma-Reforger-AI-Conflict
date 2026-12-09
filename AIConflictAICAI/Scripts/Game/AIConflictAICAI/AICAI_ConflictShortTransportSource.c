class AICAI_ConflictShortTransportSource : AICAI_ConflictTransportRouteSource
{
	protected AICF_MatchController m_Match;

	void AICAI_ConflictShortTransportSource(AICF_MatchController match)
	{
		m_Match = match;
	}

	override AICAI_ConflictTransportPlan Offer(AICF_TransportTrip trip, AICF_StrategicAssignmentSnapshot assignment,
		AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		if (!m_Match || !trip || !assignment || !AICAI_ConflictRuntime.Select(slot, faction)
			|| !m_Match.AICAI_OwnTransportTrip(slot, trip) || !trip.GetLease())
			return null;
		Vehicle vehicle = trip.GetLease().GetVehicle();
		AICAI_VehicleDriveProfile drive = AICAI_VehicleDriveProfile.ForVehicle(vehicle);
		ChimeraAIWorld ai = ChimeraAIWorld.Cast(GetGame().GetAIWorld());
		if (!drive || !ai || !ai.GetRoadNetworkManager())
			return null;
		vector exit;
		if (!ai.GetRoadNetworkManager().GetReachableWaypointInRoad(vehicle.GetOrigin(), assignment.GetTargetPosition(),
			m_Match.AICAI_DismountRoadSearchRadius(), exit))
			return null;
		vector minimum, maximum;
		vehicle.GetBounds(minimum, maximum);
		float width = maximum[0] - minimum[0];
		float halfLength = Math.Max(Math.AbsFloat(minimum[2]), Math.AbsFloat(maximum[2]));
		AICAI_RoadGraphProfile profile = new AICAI_RoadGraphProfile(width + 0.5, halfLength, 35, 0.15);
		return AICAI_ConflictShortArlandRoad.Build(vehicle, exit, profile, Math.Max(5, halfLength * 1.7));
	}
}

modded class AICF_MatchController
{
	protected ref AICAI_ConflictShortTransportSource m_AICAI_TransportSource;

	override protected void TryLogRosterReady()
	{
		super.TryLogRosterReady();
		string transport, own, variant;
		if (m_AICAI_TransportSource || !m_bRosterReady || !Replication.IsServer()
			|| !System.GetCLIParam("aicfOwnTransport", transport) || transport != "on"
			|| !System.GetCLIParam("aicfOwnBots", own) || own != "on"
			|| !System.GetCLIParam("aicfScenarioVariant", variant) || variant != "Stock")
			return;
		AICAI_ConflictShortTransportSource source = new AICAI_ConflictShortTransportSource(this);
		if (AICAI_ConflictTransportRouteSource.Install(this, source))
			m_AICAI_TransportSource = source;
	}

	bool AICAI_OwnTransportTrip(AICF_GroupSlot slot, AICF_TransportTrip trip)
	{
		return slot && m_VehicleCoordinator && m_VehicleCoordinator.GetTrip(slot) == trip
			&& slot.GetGroup() && FindManagedInfantrySlot(slot.GetGroup()) == slot;
	}

	bool AICAI_TransportControlsSlot(AICF_GroupSlot slot)
	{
		return m_VehicleCoordinator && m_VehicleCoordinator.IsControllingMovement(slot);
	}

	float AICAI_DismountRoadSearchRadius()
	{
		return Math.Max(25, m_Stage3Config.GetDismountDistanceMeters());
	}

	override protected void Stop(bool cleanupEntities)
	{
		if (m_AICAI_TransportSource)
			AICAI_ConflictTransportRouteSource.Uninstall(m_AICAI_TransportSource);
		m_AICAI_TransportSource = null;
		super.Stop(cleanupEntities);
	}
}

modded class AICAI_ConflictRuntime
{
	override protected void TryAcquire(AICAI_ConflictSlot entry)
	{
		if (m_Controller.AICAI_TransportControlsSlot(entry.Slot))
			return;
		super.TryAcquire(entry);
	}
}
