class AICAI_ConflictStockHqSelection
{
	protected static const vector SOUTH = "1621.77 4.045 902.667";
	protected static const vector NORTH = "1157.67 1.156 3282.46";
	protected static const float MAX_SITE_DELTA_SQ = 32 * 32;

	static bool Enabled()
	{
		if (!Replication.IsServer() || RplSession.Mode() != RplMode.Dedicated || !GetGame())
			return false;
		string world = GetGame().GetWorldFile();
		if (world != "$ArmaReforger:worlds/MP/CTI_Campaign_Arland.ent" && world != "worlds/MP/CTI_Campaign_Arland.ent")
			return false;
		string variant, calibration, fixedStart;
		return System.GetCLIParam("aicfScenarioVariant", variant) && variant == "Stock"
			&& System.GetCLIParam("aicfOwnTransportCalibration", calibration) && calibration == "on"
			&& System.GetCLIParam("aicfOwnStockNorthUSSR", fixedStart) && fixedStart == "on";
	}

	static bool Select(SCR_GameModeCampaign campaign, array<SCR_CampaignMilitaryBaseComponent> candidates,
		array<SCR_CampaignMilitaryBaseComponent> selectedHQs)
	{
		SCR_CampaignMilitaryBaseComponent south = FindSite(candidates, SOUTH);
		SCR_CampaignMilitaryBaseComponent north = FindSite(candidates, NORTH);
		if (!south || !north || south == north)
		{
			Print("AICAI_CONFLICT_STOCK_HQ stage=fallback reason=SITE_MISSING_OR_AMBIGUOUS");
			return false;
		}
		if (!OwnersCompatible(campaign, south.GetFaction(), north.GetFaction()))
		{
			Print("AICAI_CONFLICT_STOCK_HQ stage=fallback reason=NATIVE_OWNERS_INCOMPATIBLE");
			return false;
		}
		selectedHQs.Clear();
		selectedHQs.Insert(south);
		selectedHQs.Insert(north);
		PrintFormat("AICAI_CONFLICT_STOCK_HQ stage=selected south=%1 north=%2 nativeOrder=US_USSR",
			south.GetOwner().GetOrigin(), north.GetOwner().GetOrigin());
		return true;
	}

	protected static SCR_CampaignMilitaryBaseComponent FindSite(array<SCR_CampaignMilitaryBaseComponent> candidates, vector position)
	{
		SCR_CampaignMilitaryBaseComponent match;
		foreach (SCR_CampaignMilitaryBaseComponent candidate : candidates)
		{
			if (!candidate || !candidate.GetOwner() || vector.DistanceSqXZ(candidate.GetOwner().GetOrigin(), position) > MAX_SITE_DELTA_SQ)
				continue;
			if (match)
				return null;
			match = candidate;
		}
		return match;
	}

	protected static bool OwnersCompatible(SCR_GameModeCampaign campaign, Faction southOwner, Faction northOwner)
	{
		if (!campaign)
			return false;
		SCR_CampaignFaction us = campaign.GetFactionByEnum(SCR_ECampaignFaction.BLUFOR);
		SCR_CampaignFaction ussr = campaign.GetFactionByEnum(SCR_ECampaignFaction.OPFOR);
		SCR_CampaignFaction independent = campaign.GetFactionByEnum(SCR_ECampaignFaction.INDFOR);
		if (!us || us.GetFactionKey() != "US" || !ussr || ussr.GetFactionKey() != "USSR")
			return false;
		// The stock owner assignment replaces equal owners and preserves distinct playable owners.
		if (southOwner == northOwner)
			return true;
		if (southOwner == us)
			return northOwner == ussr || !northOwner || northOwner == independent;
		return northOwner == ussr && (!southOwner || southOwner == independent);
	}
}

modded class SCR_CampaignMilitaryBaseManager
{
	override void SelectHQs(notnull array<SCR_CampaignMilitaryBaseComponent> candidates,
		notnull array<SCR_CampaignMilitaryBaseComponent> controlPoints, out notnull array<SCR_CampaignMilitaryBaseComponent> selectedHQs)
	{
		if (AICAI_ConflictStockHqSelection.Enabled() && AICAI_ConflictStockHqSelection.Select(m_Campaign, candidates, selectedHQs))
			return;
		super.SelectHQs(candidates, controlPoints, selectedHQs);
	}
}
