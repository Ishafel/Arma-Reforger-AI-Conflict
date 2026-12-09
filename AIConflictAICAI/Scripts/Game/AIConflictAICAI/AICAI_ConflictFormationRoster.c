class AICAI_ConflictFormationRoster
{
	static const ResourceName US_MEDIC = "{C9E4FEAF5AAC8D8C}Prefabs/Characters/Factions/BLUFOR/US_Army/Character_US_Medic.et";
	static const ResourceName USSR_MEDIC = "{AB9726163EC1BD81}Prefabs/Characters/Factions/OPFOR/USSR_Army/Character_USSR_Medic.et";
	static const ResourceName US_OWNED_MEDIC = "{BBA5C274D8270550}Prefabs/AIConflictAICAI/AICAI_MedicUS.et";
	static const ResourceName USSR_OWNED_MEDIC = "{BBA5C274D8270551}Prefabs/AIConflictAICAI/AICAI_MedicUSSR.et";
	static const ResourceName US_OWNED_LEADER = "{D4EB7E38075156E1}Prefabs/AIConflictAICAI/AICAI_LeaderUS.et";
	static const ResourceName USSR_OWNED_LEADER = "{F42262BC1FD55F4E}Prefabs/AIConflictAICAI/AICAI_LeaderUSSR.et";
	static const ResourceName US_OWNED_MACHINE_GUNNER = "{BBA5C274D8270552}Prefabs/AIConflictAICAI/AICAI_MachineGunnerUS.et";
	static const ResourceName USSR_OWNED_MACHINE_GUNNER = "{BBA5C274D8270553}Prefabs/AIConflictAICAI/AICAI_MachineGunnerUSSR.et";
	protected static const ResourceName US_STOCK_GROUP = "{D4A1576757665D02}Prefabs/Groups/Campaign/Group_US_Defenders.et";
	protected static const ResourceName USSR_STOCK_GROUP = "{359353A0A5A52216}Prefabs/Groups/Campaign/Group_USSR_Defenders.et";

	static bool Selected(AICF_GroupSlot slot, SCR_CampaignFaction faction)
	{
		string selectedSide;
		if (!AICAI_ConflictRuntime.Select(slot, faction) || !System.GetCLIParam("aicfOwnFormationSide", selectedSide)
			|| (selectedSide != "US" && selectedSide != "USSR") || faction.GetFactionKey() != selectedSide)
			return false;
		SCR_AIGroup group = slot.GetGroup();
		AICF_MatchController match = AICF_MatchController.GetActiveController();
		return group && !group.IsDeleted() && group.GetFaction() == faction && match && match.FindManagedInfantrySlot(group) == slot;
	}

	static ResourceName ResolveOwnedMedic(string factionKey, ResourceName stockPrefab)
	{
		if (factionKey == "US" && stockPrefab == US_MEDIC)
			return US_OWNED_MEDIC;
		if (factionKey == "USSR" && stockPrefab == USSR_MEDIC)
			return USSR_OWNED_MEDIC;
		ResourceName emptyPrefab;
		return emptyPrefab;
	}

	static bool Collect(AICF_GroupSlot slot, SCR_CampaignFaction faction, notnull array<ChimeraCharacter> members)
	{
		members.Clear();
		if (!Selected(slot, faction) || !slot.IsCombatReady() || slot.IsRecruitingInfantry())
			return false;
		int size = slot.GetDesiredSize();
		if (size != 2 && (size != 3 || slot.AICAI_CompletedRoadTrip().IsEmpty()))
			return false;
		SCR_AIGroup group = slot.GetGroup();
		RplComponent replication = RplComponent.Cast(group.FindComponent(RplComponent));
		if (!replication || !replication.IsMaster() || group.GetAgentsCount() != size || group.GetPlayerCount() > 0)
			return false;
		ChimeraCharacter leader = ChimeraCharacter.Cast(slot.GetRosterMember(0));
		ChimeraCharacter medic = ChimeraCharacter.Cast(slot.GetRosterMember(1));
		ResourceName expectedLeader = US_OWNED_LEADER;
		ResourceName expectedMedic = US_OWNED_MEDIC;
		ResourceName expectedGunner = US_OWNED_MACHINE_GUNNER;
		if (faction.GetFactionKey() == "USSR")
		{
			expectedLeader = USSR_OWNED_LEADER;
			expectedMedic = USSR_OWNED_MEDIC;
			expectedGunner = USSR_OWNED_MACHINE_GUNNER;
		}
		if (!ControlledMember(leader, group, faction, expectedLeader) || !ControlledMember(medic, group, faction, expectedMedic) || leader == medic)
			return false;
		ChimeraCharacter gunner;
		if (size == 3)
		{
			gunner = ChimeraCharacter.Cast(slot.GetRosterMember(2));
			if (gunner == leader || gunner == medic || !ControlledMember(gunner, group, faction, expectedGunner))
				return false;
		}
		members.Insert(leader);
		members.Insert(medic);
		if (gunner)
			members.Insert(gunner);
		return true;
	}

	protected static bool ControlledMember(ChimeraCharacter member, SCR_AIGroup group, SCR_CampaignFaction faction, ResourceName prefab)
	{
		AIAgent agent = AICAI_MovementAdapter.FindAgent(member);
		return agent && agent.GetParentGroup() == group && !member.IsInVehicle() && AICAI_MovementAdapter.HasAuthority(member)
			&& SCR_Faction.GetEntityFaction(member) == faction && member.FindComponent(AICAI_LocomotionComponent)
			&& SCR_ResourceNameUtils.GetPrefabName(member) == prefab;
	}

	static void AuditStockPrefabs()
	{
		string enabled;
		if (!Replication.IsServer() || !System.GetCLIParam("aicfOwnFormationRosterAudit", enabled) || enabled != "on")
			return;
		AuditPrefab(US_STOCK_GROUP);
		AuditPrefab(USSR_STOCK_GROUP);
	}

	protected static void AuditPrefab(ResourceName prefab)
	{
		Resource resource = Resource.Load(prefab);
		if (!resource || !resource.IsValid())
			return;
		IEntitySource source = resource.GetResource().ToEntitySource();
		array<ResourceName> authored = {};
		if (!source || !source.Get("m_aUnitPrefabSlots", authored))
		{
			PrintFormat("AICAI_CONFLICT_FORMATION_ROSTER prefab=%1 read=0", prefab);
			return;
		}
		PrintFormat("AICAI_CONFLICT_FORMATION_ROSTER prefab=%1 read=1 authoredCount=%2", prefab, authored.Count());
		foreach (int index, ResourceName member : authored)
			PrintFormat("AICAI_CONFLICT_FORMATION_ROSTER prefab=%1 authoredIndex=%2 member=%3", prefab, index, member);
	}
}

modded class AICF_InfantryRecruitSpawner
{
	override bool FindMissingMember(AICF_GroupSlot slot, SCR_CampaignFaction faction, out ResourceName prefab, out string role, out int memberIndex)
	{
		if (!super.FindMissingMember(slot, faction, prefab, role, memberIndex))
			return false;
		if (!AICAI_ConflictFormationRoster.Selected(slot, faction) || slot.GetDesiredSize() != 2 || memberIndex != 1 || role != "MEDIC")
			return true;
		ResourceName replacement = AICAI_ConflictFormationRoster.ResolveOwnedMedic(faction.GetFactionKey(), prefab);
		if (replacement.IsEmpty())
			return true;
		Resource resource = Resource.Load(replacement);
		if (resource && resource.IsValid())
			prefab = replacement;
		return true;
	}
}
