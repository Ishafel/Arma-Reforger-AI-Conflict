class AICAI_ConflictInitialRoster
{
	protected static const ResourceName US_LEADER = "{E45F1E163F5CA080}Prefabs/Characters/Factions/BLUFOR/US_Army/Character_US_SL.et";
	protected static const ResourceName USSR_LEADER = "{5436629450D8387A}Prefabs/Characters/Factions/OPFOR/USSR_Army/Character_USSR_SL.et";
	protected static const ResourceName US_MACHINE_GUNNER = "{1623EA3AEFACA0E4}Prefabs/Characters/Factions/BLUFOR/US_Army/Character_US_MG.et";
	protected static const ResourceName USSR_MACHINE_GUNNER = "{96C784C502AC37DA}Prefabs/Characters/Factions/OPFOR/USSR_Army/Character_USSR_MG.et";
	protected static const ResourceName UAZ = "{259EE7B78C51B624}Prefabs/Vehicles/Wheeled/UAZ469/UAZ469.et";
	protected static const ResourceName BTR = "{C012BB3488BEA0C2}Prefabs/Vehicles/Wheeled/BTR70/BTR70.et";

	static int Select(AICF_FactionState state, SCR_CampaignFaction faction)
	{
		if (!state || !faction || state.GetFactionKey() != faction.GetFactionKey()
			|| !AICAI_ConflictRuntime.Select(state.GetSlot(0), faction))
			return 0;
		string side, size;
		if (!System.GetCLIParam("aicfOwnFormationSide", side) || side != faction.GetFactionKey()
			|| (side != "US" && side != "USSR") || !System.GetCLIParam("aicfOwnInitialRoster", size))
			return 0;
		if (size == "2")
			return 2;
		string transport;
		if (size == "3" && System.GetCLIParam("aicfOwnTransport", transport) && transport == "on")
			return 3;
		return 0;
	}

	protected static bool FillPrefabs(FactionKey side, int count, notnull array<ResourceName> stock, notnull array<ResourceName> own)
	{
		stock.Clear();
		own.Clear();
		if (count != 2 && count != 3)
			return false;
		if (side == "US")
		{
			stock.Insert(US_LEADER);
			stock.Insert(AICAI_ConflictFormationRoster.US_MEDIC);
			own.Insert(AICAI_ConflictFormationRoster.US_OWNED_LEADER);
			own.Insert(AICAI_ConflictFormationRoster.US_OWNED_MEDIC);
			if (count == 3)
			{
				stock.Insert(US_MACHINE_GUNNER);
				own.Insert(AICAI_ConflictFormationRoster.US_OWNED_MACHINE_GUNNER);
			}
			return true;
		}
		if (side == "USSR")
		{
			stock.Insert(USSR_LEADER);
			stock.Insert(AICAI_ConflictFormationRoster.USSR_MEDIC);
			own.Insert(AICAI_ConflictFormationRoster.USSR_OWNED_LEADER);
			own.Insert(AICAI_ConflictFormationRoster.USSR_OWNED_MEDIC);
			if (count == 3)
			{
				stock.Insert(USSR_MACHINE_GUNNER);
				own.Insert(AICAI_ConflictFormationRoster.USSR_OWNED_MACHINE_GUNNER);
			}
			return true;
		}
		return false;
	}

	static bool Preflight(FactionKey side, int count)
	{
		array<ResourceName> stock = {};
		array<ResourceName> own = {};
		if (!FillPrefabs(side, count, stock, own))
			return false;
		foreach (ResourceName prefab : own)
		{
			Resource resource = Resource.Load(prefab);
			if (!resource || !resource.IsValid())
				return false;
		}
		return true;
	}

	static int PrepareTransportPreset(AICF_GroupSlot slot, SCR_CampaignFaction faction, int size)
	{
		string vehicleCase;
		if (size != 3 || slot.HasVehiclePreset() || !System.GetCLIParam("aicfOwnInitialVehicle", vehicleCase))
			return -1;
		ResourceName prefab;
		if (vehicleCase == "uaz")
			prefab = UAZ;
		else if (vehicleCase == "btr")
			prefab = BTR;
		else
			return -1;
		AICF_VehiclePresetCatalog catalog = new AICF_VehiclePresetCatalog(faction);
		string reason;
		bool accepted;
		if (catalog.Inspect(prefab, reason))
		{
			AICF_VehiclePreset preset = catalog.Draft(prefab);
			array<int> members = {0, 1, 2};
			array<int> mandatory = {};
			int pilots;
			AICF_ContentProfile profile = AICF_ContentProfile.GetActive();
			FactionKey side = profile.GetStableFactionKey(faction.GetFactionKey());
			foreach (int index, BaseCompartmentSlot seat : catalog.Seats())
			{
				if (seat && seat.GetType() == ECompartmentType.PILOT)
					pilots++;
				if (profile.IsVehiclePresetCrewSeat(prefab, side, seat))
					mandatory.Insert(index);
			}
			accepted = pilots == 1 && preset && AICF_VehicleSeatAssignment.AutoAssign(preset, members, mandatory)
				&& preset.m_aMembers.Contains(0) && preset.m_aMembers.Contains(1) && preset.m_aMembers.Contains(2)
				&& slot.SetVehiclePreset(preset, slot.GetVehiclePresetRevision());
			if (!accepted)
				reason = "PRESET_OR_CREW_UNAVAILABLE";
		}
		catalog.Clear();
		PrintFormat("AICAI_CONFLICT_INITIAL_ROSTER faction=%1 slot=%2 stage=vehiclePreset vehicle=%3 accepted=%4 reason=%5",
			faction.GetFactionKey(), slot.GetSlotId(), prefab, accepted, reason);
		if (accepted)
			return slot.GetVehiclePresetRevision();
		return -1;
	}

	// Invoke from Runtime.Add after stock ConfigureManagedRoster and before super.BindManagedGroup.
	static bool ReplaceBeforeSpawn(AICF_GroupSlot slot, SCR_CampaignFaction faction, SCR_AIGroup group, out ResourceName replacementLeader)
	{
		replacementLeader = ResourceName.Empty;
		if (!Replication.IsServer() || !slot || !faction || !group || group.IsDeleted() || group.GetFaction() != faction
			|| group.GetAgentsCount() != 0 || group.GetPlayerCount() != 0 || slot.GetGroup() || slot.GetState() != AICF_EGroupSlotState.SPAWNING
			|| slot.IsRosterSpawnRequested() || !slot.AICAI_MatchesInitialOwnRosterFaction(faction.GetFactionKey()) || !group.m_aUnitPrefabSlots)
			return false;
		int count = slot.AICAI_GetInitialOwnRosterSize();
		array<ResourceName> stock = {};
		array<ResourceName> own = {};
		if (group.m_aUnitPrefabSlots.Count() != count || !FillPrefabs(faction.GetFactionKey(), count, stock, own))
			return false;
		for (int index = 0; index < count; index++)
		{
			if (group.m_aUnitPrefabSlots[index] != stock[index])
			{
				PrintFormat("AICAI_CONFLICT_INITIAL_ROSTER faction=%1 slot=%2 generation=%3 position=%4 result=nativePrefabMismatch expected=%5 actual=%6",
					faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), index, stock[index], group.m_aUnitPrefabSlots[index]);
				return false;
			}
			Resource resource = Resource.Load(own[index]);
			if (!resource || !resource.IsValid())
				return false;
		}
		for (int member = 0; member < count; member++)
		{
			group.m_aUnitPrefabSlots[member] = own[member];
			PrintFormat("AICAI_CONFLICT_INITIAL_ROSTER faction=%1 slot=%2 generation=%3 group=%4 position=%5 source=%6 prefab=%7",
				faction.GetFactionKey(), slot.GetSlotId(), slot.GetSpawnGeneration(), group.GetID(), member, stock[member], own[member]);
		}
		replacementLeader = own[0];
		return true;
	}
}

modded class AICF_GroupSlot
{
	protected int m_iAICAI_InitialRosterSize, m_iAICAI_InitialRosterGeneration;
	protected FactionKey m_sAICAI_InitialRosterFaction;

	bool AICAI_PrepareInitialOwnRoster(FactionKey side, int count)
	{
		if (!Replication.IsServer() || GetSlotId() != 0 || GetState() != AICF_EGroupSlotState.EMPTY || GetGroup()
			|| GetUnitType() != AICF_EGroupUnitType.INFANTRY || (count != 2 && count != 3) || (side != "US" && side != "USSR"))
			return false;
		m_iAICAI_InitialRosterSize = count;
		m_iAICAI_InitialRosterGeneration = GetSpawnGeneration() + 1;
		m_sAICAI_InitialRosterFaction = side;
		SetDesiredSize(count);
		return true;
	}

	void AICAI_ClearUnboundInitialOwnRoster(int previousDesiredSize, int installedPresetRevision)
	{
		if (!m_iAICAI_InitialRosterSize || GetGroup() || GetState() != AICF_EGroupSlotState.EMPTY)
			return;
		m_iAICAI_InitialRosterSize = 0;
		m_iAICAI_InitialRosterGeneration = 0;
		m_sAICAI_InitialRosterFaction = string.Empty;
		if (installedPresetRevision >= 0)
			SetVehiclePreset(null, installedPresetRevision);
		SetDesiredSize(previousDesiredSize);
	}

	int AICAI_GetInitialOwnRosterSize()
	{
		if (!m_iAICAI_InitialRosterSize || GetSpawnGeneration() != m_iAICAI_InitialRosterGeneration || IsReplacementDeployment()
			|| GetUnitType() != AICF_EGroupUnitType.INFANTRY || (GetState() != AICF_EGroupSlotState.SPAWNING && GetState() != AICF_EGroupSlotState.READY))
			return 0;
		return m_iAICAI_InitialRosterSize;
	}

	bool AICAI_MatchesInitialOwnRosterFaction(FactionKey side)
	{
		return AICAI_GetInitialOwnRosterSize() > 0 && m_sAICAI_InitialRosterFaction == side;
	}

	override int GetDeploymentSize()
	{
		int seeded = AICAI_GetInitialOwnRosterSize();
		if (seeded)
			return seeded;
		return super.GetDeploymentSize();
	}

	override bool MarkReady()
	{
		bool ready = super.MarkReady();
		if (ready && AICAI_GetInitialOwnRosterSize() > 0)
			CompleteInfantryMusterIfReady();
		return ready;
	}
}

modded class AICF_MatchController
{
	override protected bool SpawnInitialRoster(AICF_FactionState factionState, SCR_CampaignFaction faction)
	{
		if (m_bStopped || AICF_MatchController.GetActiveController() != this)
			return super.SpawnInitialRoster(factionState, faction);
		int count = AICAI_ConflictInitialRoster.Select(factionState, faction);
		if (!count)
			return super.SpawnInitialRoster(factionState, faction);
		if (!AICAI_ConflictInitialRoster.Preflight(faction.GetFactionKey(), count))
		{
			PrintFormat("AICAI_CONFLICT_INITIAL_ROSTER faction=%1 slot=0 expected=%2 result=prefabUnavailable", faction.GetFactionKey(), count);
			return super.SpawnInitialRoster(factionState, faction);
		}
		AICF_GroupSlot slot = factionState.GetSlot(0);
		int previousDesiredSize = slot.GetDesiredSize();
		if (!slot.AICAI_PrepareInitialOwnRoster(faction.GetFactionKey(), count))
			return super.SpawnInitialRoster(factionState, faction);
		int installedPresetRevision = AICAI_ConflictInitialRoster.PrepareTransportPreset(slot, faction, count);
		if (count == 3 && !slot.HasVehiclePreset())
		{
			slot.AICAI_ClearUnboundInitialOwnRoster(previousDesiredSize, installedPresetRevision);
			return super.SpawnInitialRoster(factionState, faction);
		}
		PrintFormat("AICAI_CONFLICT_INITIAL_ROSTER faction=%1 slot=0 generation=%2 expected=%3 stage=beforeNativeSpawn",
			faction.GetFactionKey(), slot.GetSpawnGeneration() + 1, count);
		bool accepted = super.SpawnInitialRoster(factionState, faction);
		slot.AICAI_ClearUnboundInitialOwnRoster(previousDesiredSize, installedPresetRevision);
		return accepted;
	}
}
