class AICAI_ConflictRoadCalibration
{
	static const vector SITE = "1196.51 0.907889 3285.14";
	static const vector EXIT = "1196.216 0.965 3307.95";
	static const float SITE_RADIUS = 1.5;
	static const float FOOT_LIMIT = 60;
	protected static const vector BASE_AREA = "1154.14 1.35 3280.34";
	protected static const ResourceName BTR = "{C012BB3488BEA0C2}Prefabs/Vehicles/Wheeled/BTR70/BTR70.et";
	protected static const ResourceName UAZ = "{259EE7B78C51B624}Prefabs/Vehicles/Wheeled/UAZ469/UAZ469.et";

	static bool Enabled()
	{
		if (!Replication.IsServer() || !GetGame())
			return false;
		string calibration, own, transport, variant, vehicle;
		string world = GetGame().GetWorldFile();
		return (world == "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent" || world == "worlds/MP/CTI_Campaign_Arland.ent")
			&& System.GetCLIParam("aicfOwnTransportCalibration", calibration) && calibration == "on"
			&& System.GetCLIParam("aicfScenarioVariant", variant) && variant == "Stock"
			&& System.GetCLIParam("aicfOwnBots", own) && own == "on"
			&& System.GetCLIParam("aicfOwnTransport", transport) && transport == "on"
			&& System.GetCLIParam("aicfOwnInitialVehicle", vehicle) && (vehicle == "btr" || vehicle == "uaz");
	}

	static bool MatchesSlot(AICF_GroupSlot slot, SCR_AIGroup group, SCR_CampaignFaction faction)
	{
		if (!MatchesDeployment(slot, group, faction))
			return false;
		return slot.GetOperationalPosture() == "AREA_SECURITY" && slot.GetTargetKind() == AICF_EOrderTargetKind.BASE
			&& MatchesBase(slot.GetTargetBase(), faction);
	}

	static bool MatchesDeployment(AICF_GroupSlot slot, SCR_AIGroup group, SCR_CampaignFaction faction)
	{
		if (!slot || !group || !faction || group.GetFaction() != faction || slot.GetGroup() != group)
			return false;
		return group.GetPlayerCount() == 0 && group.GetAgentsCount() == 3
			&& AICF_GroupRuntime.CountAliveAgents(group) == 3 && slot.GetSlotId() == 0
			&& slot.GetSpawnGeneration() == 1 && slot.IsCombatReady() && slot.GetDesiredSize() == 3
			&& slot.AICAI_MatchesInitialOwnRosterFaction(faction.GetFactionKey());
	}

	static bool MatchesBase(SCR_CampaignMilitaryBaseComponent target, SCR_CampaignFaction faction)
	{
		if (!target || !faction || !target.GetOwner() || !target.IsInitialized()
			|| target.GetFaction() != faction || target.GetType() == SCR_ECampaignBaseType.RELAY
			|| !target.GetSpawnPoint() || target.GetCaptureState() != SCR_EBaseCaptureState.NONE || target.IsBeingCaptured())
			return false;
		vector position = target.GetOwner().GetOrigin();
		return vector.DistanceXZ(position, BASE_AREA) <= 32 && Math.AbsFloat(position[1] - BASE_AREA[1]) <= 4;
	}

	static bool MatchesTrip(AICF_TransportTrip trip, AICF_StrategicAssignmentSnapshot assignment,
		AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		if (!trip || !assignment || !MatchesSlot(slot, assignment.GetGroup(), faction)
			|| assignment.GetSlotId() != slot.GetSlotId() || assignment.GetGroupGeneration() != slot.GetSpawnGeneration()
			|| assignment.GetFactionKey() != faction.GetFactionKey() || assignment.GetPosture() != "AREA_SECURITY"
			|| assignment.GetTargetBase() != slot.GetTargetBase() || assignment.GetTargetKind() != AICF_EOrderTargetKind.BASE)
			return false;
		AICF_StrategicAssignmentSnapshot current = trip.GetAssignment();
		AICF_VehiclePreset preset = trip.GetVehiclePreset();
		if (!MatchesPreset(preset, faction) || !trip.IsVehiclePresetCurrent() || !current
			|| current.GetGroup() != assignment.GetGroup() || !current.MatchesAssignmentRevision(assignment)
			|| slot.GetStrategicAssignmentRevision() != assignment.GetAssignmentRevision())
			return false;
		vector location = assignment.GetTargetPosition();
		return vector.DistanceXZ(location, BASE_AREA) <= 32
			&& Math.AbsFloat(location[1] - BASE_AREA[1]) <= 4 && vector.DistanceXZ(location, EXIT) <= FOOT_LIMIT;
	}

	static bool MatchesPreset(AICF_VehiclePreset preset, SCR_CampaignFaction faction)
	{
		string vehicle;
		if (!preset || !faction || preset.m_sFaction != faction.GetFactionKey() || !System.GetCLIParam("aicfOwnInitialVehicle", vehicle))
			return false;
		return (vehicle == "btr" && preset.m_sPrefab == BTR) || (vehicle == "uaz" && preset.m_sPrefab == UAZ);
	}

	static bool MatchesMeasuredRoad(vector departure)
	{
		ChimeraAIWorld ai = ChimeraAIWorld.Cast(GetGame().GetAIWorld());
		if (!ai || !ai.GetRoadNetworkManager())
			return false;
		RoadNetworkManager roads = ai.GetRoadNetworkManager();
		BaseRoad siteRoad, exitRoad, departureRoad;
		float siteDistance, exitDistance, departureDistance;
		roads.GetClosestRoad(SITE, siteRoad, siteDistance, true);
		roads.GetClosestRoad(EXIT, exitRoad, exitDistance, true);
		roads.GetClosestRoad(departure, departureRoad, departureDistance, true);
		return siteRoad && siteRoad == exitRoad && siteRoad == departureRoad && siteDistance <= 0.75
			&& exitDistance <= 0.75 && departureDistance <= SITE_RADIUS && Math.AbsFloat(siteRoad.GetWidth() - 4.5) <= 0.15;
	}

	static bool RequestFootTiles(SCR_AIGroup group)
	{
		if (!group)
			return false;
		AIPathfindingComponent pathfinding = AIPathfindingComponent.Cast(group.FindComponent(AIPathfindingComponent));
		NavmeshWorldComponent navmesh;
		if (pathfinding)
			navmesh = pathfinding.GetNavmeshComponent();
		if (!navmesh)
			return false;
		array<vector> points = {SITE, EXIT, SITE + "4 0 4", SITE + "-4 0 4", SITE + "4 0 -4", SITE + "-4 0 -4"};
		bool ready = true;
		foreach (vector point : points)
		{
			if (navmesh.IsTileLoaded(point))
				continue;
			ready = false;
			if (!navmesh.IsTileRequested(point))
				navmesh.LoadTileIn(point);
		}
		return ready;
	}

	// A route preview from three separated positions on the west verge.
	// Actual occupants' exit points and walks belong to the post-dismount run.
	static int PreviewFoot(SCR_AIGroup group, vector exit, vector target)
	{
		AIPathfindingComponent pathfinding = AIPathfindingComponent.Cast(group.FindComponent(AIPathfindingComponent));
		BaseWorld world = group.GetWorld();
		if (!pathfinding || !world || !pathfinding.GetNavmeshComponent())
			return 0;
		vector goal;
		if (!pathfinding.GetClosestPositionOnNavmesh(target, "1.5 1.5 1.5", goal) || vector.Distance(goal, target) > 1.5)
			return 0;
		array<vector> offsets = { "-6 0 -3", "-6 0 0", "-6 0 3" };
		int covered;
		foreach (vector offset : offsets)
		{
			vector verge = exit + offset;
			verge[1] = world.GetSurfaceY(verge[0], verge[2]);
			vector start, hit;
			if (!pathfinding.GetClosestPositionOnNavmesh(verge, "1.5 1.5 1.5", start) || vector.Distance(verge, start) > 1.5
				|| vector.Distance(exit, start) + vector.Distance(start, goal) + vector.Distance(goal, target) > FOOT_LIMIT
				|| !pathfinding.RayTrace(start, goal, hit))
				continue;
			TraceSphere trace = new TraceSphere();
			trace.Start = start + "0 0.75 0";
			trace.End = goal + "0 0.75 0";
			trace.Radius = 0.46;
			trace.Flags = TraceFlags.ENTS;
			trace.TargetLayers = EPhysicsLayerDefs.Static | EPhysicsLayerDefs.Dynamic;
			if (world.TraceMove(trace) >= 1)
				covered++;
		}
		return covered;
	}
}

modded class AICF_OrderPlanner
{
	override protected bool ReplaceOrder(AICF_GroupSlot slot, SCR_CampaignFaction faction, SCR_CampaignMilitaryBaseComponent target,
		string reason, string posture, string trigger, bool loneSurvivorRetreat = false,
		AICF_EStrategicDecisionAuthority decisionAuthority = AICF_EStrategicDecisionAuthority.AI_COMMANDER,
		bool systemHold = false, bool updateStrategicIntent = true, bool recoverStuckRoute = false)
	{
		if (reason == "INITIAL_DEPLOYMENT" && decisionAuthority == AICF_EStrategicDecisionAuthority.AI_COMMANDER
			&& AICAI_ConflictRoadCalibration.Enabled() && slot && faction)
		{
			SCR_CampaignMilitaryBaseComponent home = faction.GetMainBase();
			if (AICAI_ConflictRoadCalibration.MatchesDeployment(slot, slot.GetGroup(), faction))
			{
				bool applicable = AICAI_ConflictRoadCalibration.MatchesBase(home, faction);
				PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=assignment selected=%1 faction=%2 home=%3", applicable,
					faction.GetFactionKey(), AICF_Stage1Diagnostics.BaseKey(home));
				if (applicable)
				{
					target = home;
					posture = "AREA_SECURITY";
					trigger = "AICAI_ROAD_CALIBRATION";
				}
			}
		}
		return super.ReplaceOrder(slot, faction, target, reason, posture, trigger, loneSurvivorRetreat,
			decisionAuthority, systemHold, updateStrategicIntent, recoverStuckRoute);
	}
}

modded class AICF_MatchController
{
	AICF_GroupSlot AICAI_RoadCalibrationSlot(SCR_AIGroup group, SCR_CampaignFaction faction)
	{
		if (!Replication.IsServer() || !m_bStarted || m_bStopped || AICF_MatchController.GetActiveController() != this
			|| !group || group.GetFaction() != faction)
			return null;
		AICF_FactionState state;
		if (faction == m_USFaction)
			state = m_USState;
		else if (faction == m_USSRFaction)
			state = m_USSRState;
		if (!state)
			return null;
		AICF_GroupSlot slot = state.GetSlot(0);
		if (slot && slot.GetGroup() == group)
			return slot;
		return null;
	}

	AICF_TransportTrip AICAI_RoadCalibrationTrip(AICF_GroupSlot slot)
	{
		if (!slot || !m_VehicleCoordinator)
			return null;
		return m_VehicleCoordinator.GetTrip(slot);
	}
}

modded class AICF_AICommander
{
	override bool ReconcileStrategicOrder(AICF_GroupSlot slot, string reason, int minimumDwellMs, int stableCandidateMs,
		bool waypointSuspendedByVehicle = false)
	{
		// Keep the calibration assignment's observation window bounded. A change of
		// owner invalidates MatchesSlot immediately and native reconciliation resumes.
		if (AICAI_ConflictRoadCalibration.Enabled() && slot && slot.GetStrategicAssignmentAgeMs() < 180000
			&& AICAI_ConflictRoadCalibration.MatchesSlot(slot, slot.GetGroup(), GetFaction()))
			return false;
		return super.ReconcileStrategicOrder(slot, reason, minimumDwellMs, stableCandidateMs, waypointSuspendedByVehicle);
	}
}

modded class AICF_VehicleSpawner
{
	override bool TrySelectSiteForAcquisition(SCR_GameModeCampaign campaign, SCR_CampaignFaction faction, SCR_AIGroup group,
		AICF_ConflictAdapter conflictAdapter, vector preferredPosition, float maximumSpawnDistanceMeters,
		float maximumBoardingDistanceMeters, string identityContext, int requestGeneration, int attempt, bool preflightOnly,
		out AICF_VehicleSpawnSiteSelection selection)
	{
		if (AICAI_ConflictRoadCalibration.Enabled() && preflightOnly)
		{
			AICF_MatchController match = AICF_MatchController.GetActiveController();
			AICF_GroupSlot slot;
			if (match)
				slot = match.AICAI_RoadCalibrationSlot(group, faction);
			if (AICAI_ConflictRoadCalibration.MatchesSlot(slot, group, faction) && slot.GetStrategicAssignmentAgeMs() < 15000
				&& AICAI_ConflictRoadCalibration.MatchesPreset(AICF_VehiclePreset.Decode(slot.GetVehiclePresetData()), faction)
				&& !AICAI_ConflictRoadCalibration.RequestFootTiles(group))
			{
				selection = new AICF_VehicleSpawnSiteSelection();
				selection.m_sFailureReason = "AICAI_ROAD_TILES_PENDING";
				selection.m_bRetryable = true;
				return false;
			}
		}
		return super.TrySelectSiteForAcquisition(campaign, faction, group, conflictAdapter, preferredPosition, maximumSpawnDistanceMeters,
			maximumBoardingDistanceMeters, identityContext, requestGeneration, attempt, preflightOnly, selection);
	}

	override protected AICF_VehicleSpawnSiteEvaluation EvaluateAcquisitionBasePositions(
		SCR_CampaignFaction faction, SCR_AIGroup group, SCR_CampaignMilitaryBaseComponent candidateBase,
		float maximumBoardingDistanceMeters, string identityContext, int requestGeneration, int attempt, bool preflightOnly)
	{
		if (AICAI_ConflictRoadCalibration.Enabled() && AICAI_ConflictRoadCalibration.MatchesBase(candidateBase, faction))
		{
			AICF_MatchController match = AICF_MatchController.GetActiveController();
			AICF_GroupSlot slot;
			AICF_TransportTrip trip;
			if (match && group)
			{
				slot = match.AICAI_RoadCalibrationSlot(group, faction);
				trip = match.AICAI_RoadCalibrationTrip(slot);
			}
			bool eligible;
			if (trip)
				eligible = trip.GetPhase() == AICF_ETransportTripPhase.WAITING_FOR_SITE
					&& AICAI_ConflictRoadCalibration.MatchesTrip(trip, trip.GetAssignment(), slot, faction);
			else if (AICAI_ConflictRoadCalibration.MatchesSlot(slot, group, faction))
				eligible = AICAI_ConflictRoadCalibration.MatchesPreset(AICF_VehiclePreset.Decode(slot.GetVehiclePresetData()), faction);
			if (eligible)
			{
				AICF_VehicleSpawnSiteEvaluation roadPad = AICAI_EvaluateCalibrationPad(
					faction, group, candidateBase, maximumBoardingDistanceMeters, identityContext, requestGeneration, attempt, preflightOnly);
				if (roadPad && roadPad.m_sResult == "SELECTED")
					return roadPad;
			}
		}
		return super.EvaluateAcquisitionBasePositions(
			faction, group, candidateBase, maximumBoardingDistanceMeters, identityContext, requestGeneration, attempt, preflightOnly);
	}

	protected AICF_VehicleSpawnSiteEvaluation AICAI_EvaluateCalibrationPad(
		SCR_CampaignFaction faction, SCR_AIGroup group, SCR_CampaignMilitaryBaseComponent candidateBase,
		float maximumBoardingDistanceMeters, string identityContext, int requestGeneration, int attempt, bool preflightOnly)
	{
		BaseWorld world = candidateBase.GetOwner().GetWorld();
		if (!world)
			return null;
		vector center = AICAI_ConflictRoadCalibration.SITE;
		center[1] = world.GetSurfaceY(center[0], center[2]);
		vector position;
		if (!SCR_WorldTools.FindEmptyTerrainPosition(position, center, AICAI_ConflictRoadCalibration.SITE_RADIUS,
			VEHICLE_CLEARANCE_RADIUS_METERS, VEHICLE_CLEARANCE_HEIGHT_METERS, TraceFlags.ENTS | TraceFlags.OCEAN, world)
			|| vector.DistanceXZ(position, center) > AICAI_ConflictRoadCalibration.SITE_RADIUS
			|| !AICAI_ConflictRoadCalibration.MatchesMeasuredRoad(position))
		{
			PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=pad result=ROAD_PAD_UNAVAILABLE %1 center=%2", identityContext, center);
			return null;
		}
		AICF_VehicleSpawnSiteEvaluation result = new AICF_VehicleSpawnSiteEvaluation();
		result.m_Base = candidateBase;
		result.m_iCandidatePositionCount = 1;
		EvaluateAcquisitionPosition(result, faction, group, candidateBase, position, 0,
			maximumBoardingDistanceMeters, identityContext, requestGeneration, attempt, preflightOnly);
		string status = result.m_sResult;
		if (status.IsEmpty())
			status = "NATIVE_PAD_REJECTED";
		PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=pad result=%1 %2 planned=%3",
			status, identityContext, position);
		return result;
	}
}

modded class AICAI_ConflictShortTransportSource
{
	override AICAI_ConflictTransportPlan Offer(AICF_TransportTrip trip, AICF_StrategicAssignmentSnapshot assignment,
		AICF_GroupSlot slot, AICF_FactionFleet fleet, SCR_CampaignFaction faction)
	{
		if (!AICAI_ConflictRoadCalibration.Enabled() || !m_Match || !m_Match.AICAI_OwnTransportTrip(slot, trip)
			|| !AICAI_ConflictRoadCalibration.MatchesTrip(trip, assignment, slot, faction))
			return super.Offer(trip, assignment, slot, fleet, faction);

		AICF_VehicleLease lease = trip.GetLease();
		Vehicle vehicle;
		if (lease)
			vehicle = lease.GetVehicle();
		if (!AICAI_VehicleDriveProfile.ForVehicle(vehicle) || lease.GetPrefab() != trip.GetVehiclePreset().m_sPrefab
			|| vector.DistanceXZ(vehicle.GetOrigin(), AICAI_ConflictRoadCalibration.SITE) > AICAI_ConflictRoadCalibration.SITE_RADIUS
			|| !AICAI_ConflictRoadCalibration.MatchesMeasuredRoad(vehicle.GetOrigin()))
		{
			PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=route trip=%1 result=DEPARTURE_UNVERIFIED", trip.GetOperationId());
			return null;
		}

		vector minimum, maximum;
		vehicle.GetBounds(minimum, maximum);
		float width = maximum[0] - minimum[0];
		float halfLength = Math.Max(Math.AbsFloat(minimum[2]), Math.AbsFloat(maximum[2]));
		AICAI_RoadGraphProfile profile = new AICAI_RoadGraphProfile(width + 0.5, halfLength, 35, 0.15);
		AICAI_ConflictTransportPlan plan = AICAI_ConflictShortArlandRoad.Build(
			vehicle, AICAI_ConflictRoadCalibration.EXIT, profile, Math.Max(5, halfLength * 1.7));
		if (!plan)
		{
			PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=route trip=%1 result=CORRIDOR_UNVERIFIED", trip.GetOperationId());
			return null;
		}
		vector target = assignment.GetTargetPosition();
		float footMetres = vector.DistanceXZ(plan.DismountPosition, target);
		if (footMetres > AICAI_ConflictRoadCalibration.FOOT_LIMIT)
			return null;
		int preview = AICAI_ConflictRoadCalibration.PreviewFoot(assignment.GetGroup(), plan.DismountPosition, target);
		PrintFormat("AICAI_CONFLICT_ROAD_CALIBRATION stage=route trip=%1 result=OFFERED from=%2 exit=%3 assigned=%4 foot_xz_m=%5 foot_preview_clear=%6",
			trip.GetOperationId(), vehicle.GetOrigin(), plan.DismountPosition, target, footMetres, preview);
		return plan;
	}
}
