// Optional Stock diagnostic. Install in AIConflictAICAI in an isolated snapshot.
modded class SCR_PlayerController
{
	int AICAI_GetFormationUiProbeRequest()
	{
		return m_AICAI_ConflictFormationUiRequest;
	}
}

modded class SCR_SpawnPointSpawnHandlerComponent
{
	override protected bool CanRequestSpawn_S(SCR_SpawnRequestComponent requestComponent, SCR_SpawnData data, out SCR_ESpawnResult result)
	{
		bool allowed = super.CanRequestSpawn_S(requestComponent, data, result);
		string probe, playerIdSetting;
		if (allowed || !System.GetCLIParam("aicaiConflictFormationProbe", probe) || probe != "authorized"
			|| !System.GetCLIParam("aicfOwnFormationProbePlayer", playerIdSetting))
			return allowed;
		int playerId = requestComponent.GetPlayerId();
		if (playerId != playerIdSetting.ToInt())
			return allowed;
		SCR_SpawnPointSpawnData pointData = SCR_SpawnPointSpawnData.Cast(data);
		if (!pointData)
			return allowed;
		SCR_SpawnPoint point = pointData.GetSpawnPoint();
		SCR_RespawnSystemComponent system = GetRespawnSystemComponent();
		SCR_SpawnLogic logic;
		if (system)
			logic = system.GetSpawnLogic();
		bool eligible = logic && logic.CanRequestSpawn_S(playerId);
		PlayerController controller = requestComponent.GetPlayerController();
		SCR_PlayerLoadoutComponent loadoutOwner;
		if (controller)
			loadoutOwner = SCR_PlayerLoadoutComponent.Cast(controller.FindComponent(SCR_PlayerLoadoutComponent));
		ResourceName assigned;
		if (loadoutOwner && loadoutOwner.GetLoadout())
			assigned = loadoutOwner.GetLoadout().GetLoadoutResource();
		SCR_ESpawnResult reservationResult;
		bool canReserve = point && point.CanReserveFor_S(playerId, reservationResult);
		string kind;
		if (point)
			kind = point.Type().ToString();
		PrintFormat("AICAI_CONFLICT_FORMATION_UI stage=serverSpawnGate player=%1 point=%2 kind=%3 eligible=%4 canReserve=%5 reserveCode=%6 code=%7 loadout=%8",
			playerId, pointData.GetRplId().AsString(), kind, eligible, canReserve, reservationResult, result, assigned);
		return allowed;
	}
}

modded class AICF_StrategicUIController
{
	protected static const int AICAI_UI_PROBE_SLOT = 0;
	protected string m_AICAI_UiProbeRun, m_AICAI_UiProbeOption, m_AICAI_UiProbeWaiting;
	protected int m_AICAI_UiProbeStartedAt, m_AICAI_UiProbeRequest, m_AICAI_UiProbeOrder;
	protected int m_AICAI_UiProbeSpawnAt, m_AICAI_UiProbeSpawnPendingUntil;
	protected RplId m_AICAI_UiProbeSpawnPoint;
	protected ref array<RplId> m_AICAI_UiProbeRejectedPoints = {};
	protected ref SCR_SpawnPointSpawnData m_AICAI_UiProbeSpawnData;
	protected float m_AICAI_UiProbeDeadline;
	protected bool m_AICAI_UiProbeInitialized, m_AICAI_UiProbeFinished, m_AICAI_UiProbeOpenedMap;
	protected bool m_AICAI_UiProbeAcceptedVisible, m_AICAI_UiProbeSucceeded, m_AICAI_UiProbeSpawnAccepted;
	protected bool m_AICAI_UiProbeSpawnApproved, m_AICAI_UiProbeSpawnChecking;
	protected SCR_PlayerController m_AICAI_UiProbePlayer;
	protected SCR_RespawnComponent m_AICAI_UiProbeRespawn;
	protected Widget m_AICAI_UiProbeControl;
	protected MenuBase m_AICAI_UiProbeMenu;

	override protected void Update()
	{
		super.Update();
		if (!m_AICAI_UiProbeInitialized)
		{
			m_AICAI_UiProbeInitialized = true;
			if (Replication.IsServer() || !System.GetCLIParam("aicaiConflictFormationUiProbe", m_AICAI_UiProbeOption)
				|| (m_AICAI_UiProbeOption != "line" && m_AICAI_UiProbeOption != "slow")
				|| !System.GetCLIParam("aicaiLocoRun", m_AICAI_UiProbeRun))
			{
				m_AICAI_UiProbeFinished = true;
				return;
			}
			m_AICAI_UiProbeStartedAt = System.GetTickCount();
		}
		if (m_AICAI_UiProbeFinished)
			return;
		if (System.GetTickCount(m_AICAI_UiProbeStartedAt) >= 75000)
		{
			AICAI_FinishFormationUiProbe(false, "timeout_" + m_AICAI_UiProbeWaiting);
			return;
		}
		if (!m_AICAI_UiProbeRequest)
			AICAI_TryFormationUiProbe();
		else
			AICAI_SampleFormationUiProbe();
	}

	protected void AICAI_TryFormationUiProbe()
	{
		m_AICAI_UiProbeWaiting = "factionOrAdvertisement";
		SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		Faction faction = SCR_FactionManager.SGetLocalPlayerFaction();
		if (!player || !faction || !player.AICAI_HasConflictFormationAdvertisement())
			return;
		if (!player.GetControlledEntity())
		{
			m_AICAI_UiProbeWaiting = "nativePlayerSpawn";
			SCR_WelcomeScreenMenu welcome = SCR_WelcomeScreenMenu.Cast(GetGame().GetMenuManager().FindMenuByPreset(ChimeraMenuPreset.WelcomeScreenMenu));
			if (welcome)
				welcome.CloseWelcomeScreenMenu();
			AICAI_RequestFormationProbeSpawn(player, faction);
			return;
		}
		m_AICAI_UiProbeWaiting = "nativeMapOpen";
		bool liveMap = AICAI_ProbeHasLiveFormationMap();
		if (!liveMap && !m_AICAI_UiProbeOpenedMap)
		{
			m_AICAI_UiProbeOpenedMap = true;
			m_AICAI_UiProbeMenu = GetGame().GetMenuManager().OpenMenu(ChimeraMenuPreset.MapMenu);
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=openMap menu=%2 possessed=%3 faction=%4", m_AICAI_UiProbeRun,
				m_AICAI_UiProbeMenu != null, player.GetControlledEntity() != null, faction.GetFactionKey());
			return;
		}
		if (!liveMap)
			return;
		m_AICAI_UiProbeWaiting = "commandPanel";
		if (!m_bCommandOpen)
		{
			if (!m_wMapToggle || m_wMapToggle.GetName() != "AICF_CommandToggle" || !m_wMapToggle.IsVisibleInHierarchy())
				return;
			Widget toggleInput = AICAI_ReadFormationProbeInput(m_wMapToggle);
			if (!toggleInput)
				return;
			AICF_StrategicUIButtonHandler toggle = AICF_StrategicUIButtonHandler.Cast(toggleInput.FindHandler(AICF_StrategicUIButtonHandler));
			if (!toggle || !toggle.OnClick(toggleInput, 0, 0, SCR_EMouseButtons.LEFT) || !m_bCommandOpen)
				return;
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=commandPanel nativeMap=1 handler=AICF_CommandToggle", m_AICAI_UiProbeRun);
		}
		if (m_iSelectedSlot != AICAI_UI_PROBE_SLOT)
			HandleButton(AICF_EStrategicUIButtonAction.SELECT_GROUP, AICAI_UI_PROBE_SLOT);
		m_AICAI_UiProbeWaiting = "formationCapability";
		AICAI_ConflictFormationCapability capability = player.AICAI_ReadConflictFormationCapability(AICAI_UI_PROBE_SLOT);
		if (!capability || !capability.GroupId.IsValid() || player.AICAI_IsConflictFormationUiPending())
			return;

		int buttonIndex = 1;
		string buttonName = "AICAI_FormationLine";
		bool alreadySelected = capability.CurrentShape == AICAI_FormationShape.Line;
		if (m_AICAI_UiProbeOption == "slow")
		{
			buttonIndex = 3;
			buttonName = "AICAI_FormationSlow";
			alreadySelected = capability.Pace == AICAI_MovementSpeed.Slow;
		}
		if (alreadySelected)
		{
			AICAI_FinishFormationUiProbe(false, "optionAlreadySelected");
			return;
		}
		m_AICAI_UiProbeWaiting = "mountedControls";
		if (m_AICAI_FormationControls.Count() != 5 || m_AICAI_FormationHandlers.Count() != 5 || !AICAI_ProbeHasVisibleFormationStatus())
			return;
		m_AICAI_UiProbeControl = m_AICAI_FormationControls[buttonIndex];
		if (!m_AICAI_UiProbeControl || m_AICAI_UiProbeControl.GetName() != buttonName
			|| m_AICAI_UiProbeControl.GetParent() != m_AICAI_FormationStrip)
			return;
		Widget input = AICAI_ReadFormationProbeInput(m_AICAI_UiProbeControl);
		if (!input)
			return;
		AICAI_ConflictFormationMapButton handler = AICAI_ConflictFormationMapButton.Cast(input.FindHandler(AICAI_ConflictFormationMapButton));
		if (!handler || handler != m_AICAI_FormationHandlers[buttonIndex])
			return;
		m_AICAI_UiProbePlayer = player;
		player.AICAI_GetConflictFormationReplies().Insert(AICAI_OnFormationUiProbeReply);
		int before = player.AICAI_GetFormationUiProbeRequest();
		bool handled = handler.OnClick(input, 0, 0, SCR_EMouseButtons.LEFT);
		m_AICAI_UiProbeRequest = player.AICAI_GetFormationUiProbeRequest();
		if (!handled || m_AICAI_UiProbeRequest <= before || !player.AICAI_IsConflictFormationUiPending())
		{
			AICAI_FinishFormationUiProbe(false, "handlerDidNotSubmit");
			return;
		}
		m_AICAI_UiProbeWaiting = "visibleAcceptAndTerminal";
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=clicked widget=%2 request=%3 slot=%4 group=%5 shapeBefore=%6 paceBefore=%7",
			m_AICAI_UiProbeRun, buttonName, m_AICAI_UiProbeRequest, AICAI_UI_PROBE_SLOT, capability.GroupId.AsString(), capability.CurrentShape, capability.Pace);
	}

	protected void AICAI_RequestFormationProbeSpawn(SCR_PlayerController player, Faction faction)
	{
		int now = System.GetTickCount();
		if (m_AICAI_UiProbeSpawnAccepted)
		{
			m_AICAI_UiProbeWaiting = "nativePlayerPossession";
			return;
		}
		if (m_AICAI_UiProbeSpawnPendingUntil > 0)
		{
			m_AICAI_UiProbeWaiting = "nativeSpawnResponse";
			if (now >= m_AICAI_UiProbeSpawnPendingUntil)
				AICAI_FinishFormationUiProbe(false, "nativeSpawnResponseMissing");
			return;
		}
		if (m_AICAI_UiProbeSpawnApproved)
		{
			m_AICAI_UiProbeSpawnApproved = false;
			m_AICAI_UiProbeSpawnPendingUntil = now + 12000;
			bool queued = m_AICAI_UiProbeRespawn.RequestSpawn(m_AICAI_UiProbeSpawnData);
			if (!queued)
				m_AICAI_UiProbeSpawnPendingUntil = 0;
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeSpawn point=%2 queued=%3 loadout=%4",
				m_AICAI_UiProbeRun, m_AICAI_UiProbeSpawnPoint.AsString(), queued, m_AICAI_UiProbeSpawnData.GetPrefab());
			return;
		}
		if (now < m_AICAI_UiProbeSpawnAt)
			return;
		m_AICAI_UiProbeSpawnAt = now + 4000;
		SCR_GroupsManagerComponent groups = SCR_GroupsManagerComponent.GetInstance();
		SCR_PlayerControllerGroupComponent membership = SCR_PlayerControllerGroupComponent.Cast(player.FindComponent(SCR_PlayerControllerGroupComponent));
		SCR_AIGroup group;
		if (groups)
			group = groups.GetPlayerGroup(player.GetPlayerId());
		if (groups && membership && !group)
		{
			m_AICAI_UiProbeWaiting = "nativePlayerGroup";
			membership.CreateAndJoinGroup(faction, true);
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeGroupRequest player=%2 faction=%3", m_AICAI_UiProbeRun, player.GetPlayerId(), faction.GetFactionKey());
			return;
		}
		SCR_RespawnComponent respawn = SCR_RespawnComponent.Cast(player.GetRespawnComponent());
		SCR_PlayerLoadoutComponent ownerLoadout = SCR_PlayerLoadoutComponent.Cast(player.FindComponent(SCR_PlayerLoadoutComponent));
		SCR_LoadoutManager loadouts = SCR_LoadoutManager.Cast(GetGame().GetLoadoutManager());
		if (!respawn || !ownerLoadout || !loadouts)
			return;
		SCR_BasePlayerLoadout loadout = ownerLoadout.GetLoadout();
		if (!loadout)
		{
			array<ref SCR_BasePlayerLoadout> available = {};
			loadouts.GetPlayerLoadoutsByFaction(faction, available);
			foreach (SCR_BasePlayerLoadout candidate : available)
			{
				SCR_FactionPlayerLoadout factionLoadout = SCR_FactionPlayerLoadout.Cast(candidate);
				if (!factionLoadout || !factionLoadout.IsLoadoutAvailableClient())
					continue;
				bool queued = ownerLoadout.RequestLoadout(factionLoadout);
				PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeLoadout queued=%2 faction=%3", m_AICAI_UiProbeRun, queued, faction.GetFactionKey());
				return;
			}
			return;
		}
		if (!m_AICAI_UiProbeRespawn)
		{
			m_AICAI_UiProbeRespawn = respawn;
			m_AICAI_UiProbeRespawn.GetOnRespawnResponseInvoker_O().Insert(AICAI_OnFormationProbeSpawnResponse);
			m_AICAI_UiProbeRespawn.GetOnCanRespawnResponseInvoker_O().Insert(AICAI_OnFormationProbeCanSpawnResponse);
		}
		SCR_CampaignFaction campaignFaction = SCR_CampaignFaction.Cast(faction);
		SCR_CampaignMilitaryBaseComponent headquarters;
		if (campaignFaction)
			headquarters = campaignFaction.GetMainBase();
		if (!headquarters || headquarters.GetFaction() != faction || !headquarters.IsInitialized())
		{
			m_AICAI_UiProbeWaiting = "nativeHeadquarters";
			return;
		}
		SCR_SpawnPoint headquartersPoint = headquarters.GetSpawnPoint();
		if (AICAI_TryFormationProbeSpawnPoint(headquartersPoint, loadout, player, group, true))
			return;
		array<SCR_SpawnPoint> points = SCR_SpawnPoint.GetSpawnPointsForFaction(faction.GetFactionKey());
		if (!points)
			return;
		foreach (SCR_SpawnPoint point : points)
		{
			if (point != headquartersPoint && AICAI_TryFormationProbeSpawnPoint(point, loadout, player, group, false))
				return;
		}
		m_AICAI_UiProbeWaiting = "nativeSpawnPoint";
		if (!m_AICAI_UiProbeRejectedPoints.IsEmpty())
		{
			m_AICAI_UiProbeRejectedPoints.Clear();
			m_AICAI_UiProbeSpawnAt = now + 10000;
		}
	}

	protected bool AICAI_TryFormationProbeSpawnPoint(SCR_SpawnPoint point, SCR_BasePlayerLoadout loadout,
		SCR_PlayerController player, SCR_AIGroup group, bool headquarters)
	{
		if (!point || !point.IsSpawnPointEnabled() || !point.IsSpawnPointActive() || !point.IsSpawnPointVisibleForPlayer(player.GetPlayerId()))
			return false;
		RplId id = point.GetRplId();
		if (!id.IsValid() || m_AICAI_UiProbeRejectedPoints.Contains(id))
			return false;
		int groupId = -1;
		if (group)
			groupId = group.GetGroupID();
		m_AICAI_UiProbeSpawnData = new SCR_SpawnPointSpawnData(loadout.GetLoadoutResource(), id);
		m_AICAI_UiProbeSpawnPoint = id;
		m_AICAI_UiProbeSpawnPendingUntil = System.GetTickCount() + 12000;
		m_AICAI_UiProbeSpawnChecking = true;
		bool queued = m_AICAI_UiProbeRespawn.CanSpawn(m_AICAI_UiProbeSpawnData);
		if (!queued)
		{
			m_AICAI_UiProbeSpawnPendingUntil = 0;
			m_AICAI_UiProbeSpawnChecking = false;
		}
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeCanSpawn point=%2 queued=%3 hq=%4 group=%5 kind=%6 name=%7 pos=%8",
			m_AICAI_UiProbeRun, id.AsString(), queued, headquarters, groupId, point.Type(), point.GetSpawnPointName(), point.GetOrigin());
		return true;
	}

	protected void AICAI_OnFormationProbeCanSpawnResponse(SCR_SpawnRequestComponent requestComponent, SCR_ESpawnResult response, SCR_SpawnData data)
	{
		if (!m_AICAI_UiProbeSpawnChecking || data != m_AICAI_UiProbeSpawnData)
			return;
		m_AICAI_UiProbeSpawnChecking = false;
		m_AICAI_UiProbeSpawnPendingUntil = 0;
		m_AICAI_UiProbeSpawnApproved = response == SCR_ESpawnResult.OK;
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeCanSpawnResponse point=%2 result=%3 code=%4",
			m_AICAI_UiProbeRun, m_AICAI_UiProbeSpawnPoint.AsString(), typename.EnumToString(SCR_ESpawnResult, response), response);
		if (!m_AICAI_UiProbeSpawnApproved && response != SCR_ESpawnResult.NOT_ALLOWED_TIMER)
			m_AICAI_UiProbeRejectedPoints.Insert(m_AICAI_UiProbeSpawnPoint);
	}

	protected void AICAI_OnFormationProbeSpawnResponse(SCR_SpawnRequestComponent requestComponent, SCR_ESpawnResult response)
	{
		if (!m_AICAI_UiProbeSpawnPendingUntil || !SCR_SpawnPointRespawnRequestComponent.Cast(requestComponent))
			return;
		m_AICAI_UiProbeSpawnPendingUntil = 0;
		m_AICAI_UiProbeSpawnAccepted = response == SCR_ESpawnResult.OK;
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=nativeSpawnResponse point=%2 result=%3 code=%4",
			m_AICAI_UiProbeRun, m_AICAI_UiProbeSpawnPoint.AsString(), typename.EnumToString(SCR_ESpawnResult, response), response);
		if (!m_AICAI_UiProbeSpawnAccepted && response != SCR_ESpawnResult.NOT_ALLOWED_TIMER)
			m_AICAI_UiProbeRejectedPoints.Insert(m_AICAI_UiProbeSpawnPoint);
	}

	protected bool AICAI_ProbeHasLiveFormationMap()
	{
		SCR_MapEntity mapEntity = SCR_MapEntity.GetMapInstance();
		if (!mapEntity || !mapEntity.IsOpen() || !mapEntity.GetMapMenuRoot())
			return false;
		MapConfiguration config = mapEntity.GetMapConfig();
		return config && config.MapEntityMode == EMapEntityMode.FULLSCREEN
			&& SCR_MapMenuUI.Cast(GetGame().GetMenuManager().GetTopMenu()) && mapEntity.GetMapMenuRoot().IsVisibleInHierarchy();
	}

	protected Widget AICAI_ReadFormationProbeInput(Widget control)
	{
		Widget input = control.FindAnyWidget(RECT_INPUT_NAME);
		if (!input)
			input = control;
		if (!input.IsVisibleInHierarchy() || !input.IsEnabledInHierarchy() || (input.GetFlags() & WidgetFlags.IGNORE_CURSOR) != 0)
			return null;
		return input;
	}

	protected bool AICAI_ProbeHasVisibleFormationStatus()
	{
		return m_bCommandOpen && m_wCommandPanel && m_AICAI_FormationStrip && m_AICAI_FormationStrip.GetParent() == m_wCommandPanel
			&& m_wCommandPanel.GetParent() == SCR_MapEntity.GetMapInstance().GetMapMenuRoot()
			&& m_AICAI_FormationStatus && m_AICAI_FormationStatus.GetParent() == m_AICAI_FormationStrip
			&& m_AICAI_FormationStatus.IsVisibleInHierarchy();
	}

	protected void AICAI_OnFormationUiProbeReply(int request, int slot, AICAI_ConflictFormationReplyStage stage, int order, float deadline, string reason)
	{
		if (m_AICAI_UiProbeFinished || request != m_AICAI_UiProbeRequest || slot != AICAI_UI_PROBE_SLOT)
			return;
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 rpc=%2 request=%3 order=%4 deadline=%5 reason=%6",
			m_AICAI_UiProbeRun, typename.EnumToString(AICAI_ConflictFormationReplyStage, stage), request, order, deadline, reason);
		if (stage == AICAI_ConflictFormationReplyStage.Accepted)
		{
			if (order <= 0 || deadline <= 0 || (m_AICAI_UiProbeOrder && (m_AICAI_UiProbeOrder != order || m_AICAI_UiProbeDeadline != deadline)))
			{
				AICAI_FinishFormationUiProbe(false, "changedOrderOrDeadline");
				return;
			}
			m_AICAI_UiProbeOrder = order;
			m_AICAI_UiProbeDeadline = deadline;
		}
		else if (stage == AICAI_ConflictFormationReplyStage.Succeeded && m_AICAI_UiProbeOrder > 0
			&& m_AICAI_UiProbeOrder == order && m_AICAI_UiProbeDeadline == deadline && reason == "APPLIED")
			m_AICAI_UiProbeSucceeded = true;
		else
		{
			AICAI_FinishFormationUiProbe(false, "reply_" + reason);
			return;
		}
		RefreshCommandPanel();
		GetGame().GetCallqueue().CallLater(AICAI_SampleFormationUiProbe, 40);
	}

	protected void AICAI_SampleFormationUiProbe()
	{
		if (m_AICAI_UiProbeFinished || !m_AICAI_UiProbeRequest)
			return;
		if (m_iSelectedSlot != AICAI_UI_PROBE_SLOT || !AICAI_ProbeHasLiveFormationMap() || !AICAI_ProbeHasVisibleFormationStatus())
		{
			AICAI_FinishFormationUiProbe(false, "lostVisibleMapOrStatus");
			return;
		}
		string visible = m_AICAI_FormationStatus.GetText();
		if (!m_AICAI_UiProbeAcceptedVisible && !m_AICAI_UiProbeSucceeded && m_AICAI_UiProbeOrder > 0 && visible == "Принято")
		{
			if (!m_AICAI_UiProbeControl || m_AICAI_UiProbeControl.IsEnabled())
			{
				AICAI_FinishFormationUiProbe(false, "controlStillEnabledWhilePending");
				return;
			}
			m_AICAI_UiProbeAcceptedVisible = true;
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=visibleAccepted request=%2 order=%3 deadline=%4 disabled=1 text=%5",
				m_AICAI_UiProbeRun, m_AICAI_UiProbeRequest, m_AICAI_UiProbeOrder, m_AICAI_UiProbeDeadline, visible);
		}
		if (m_AICAI_UiProbeSucceeded && visible == "Принято · Выполнено")
		{
			PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 stage=visibleTerminal request=%2 order=%3 deadline=%4 text=%5",
				m_AICAI_UiProbeRun, m_AICAI_UiProbeRequest, m_AICAI_UiProbeOrder, m_AICAI_UiProbeDeadline, visible);
			if (!m_AICAI_UiProbeAcceptedVisible)
				AICAI_FinishFormationUiProbe(false, "acceptedNeverVisible");
			else
				AICAI_FinishFormationUiProbe(true, "visibleAcceptedAndTerminal");
		}
	}

	protected void AICAI_FinishFormationUiProbe(bool passed, string result)
	{
		if (m_AICAI_UiProbeFinished)
			return;
		m_AICAI_UiProbeFinished = true;
		GetGame().GetCallqueue().Remove(AICAI_SampleFormationUiProbe);
		if (m_AICAI_UiProbePlayer)
			m_AICAI_UiProbePlayer.AICAI_GetConflictFormationReplies().Remove(AICAI_OnFormationUiProbeReply);
		if (m_AICAI_UiProbeRespawn)
		{
			m_AICAI_UiProbeRespawn.GetOnRespawnResponseInvoker_O().Remove(AICAI_OnFormationProbeSpawnResponse);
			m_AICAI_UiProbeRespawn.GetOnCanRespawnResponseInvoker_O().Remove(AICAI_OnFormationProbeCanSpawnResponse);
		}
		if (m_AICAI_UiProbeMenu)
			GetGame().GetMenuManager().CloseMenu(m_AICAI_UiProbeMenu);
		PrintFormat("AICAI_CONFLICT_FORMATION_UI run=%1 option=%2 result=%3 passed=%4", m_AICAI_UiProbeRun, m_AICAI_UiProbeOption, result, passed);
	}

	override void Stop()
	{
		if (m_AICAI_UiProbeInitialized && !m_AICAI_UiProbeFinished)
			AICAI_FinishFormationUiProbe(false, "strategicUiStopped");
		super.Stop();
	}
}
