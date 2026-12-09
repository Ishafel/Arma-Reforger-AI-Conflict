// Isolated from the live social matrix. The only null forwarded to the public native entry is the matched first dispatch.
class AICF_SocialLoiterTombstoneProbe
{
	protected static const ResourceName CHARACTER = "{E45F1E163F5CA080}Prefabs/Characters/Factions/BLUFOR/US_Army/Character_US_SL.et";
	protected static bool s_Started;

	static void Run()
	{
		if (s_Started || !Replication.IsServer())
			return;
		s_Started = true;
		World world = GetGame().GetWorld();
		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		params.Transform[3] = Vector(940, world.GetSurfaceY(940, 2810), 2810);
		ChimeraCharacter character = ChimeraCharacter.Cast(GetGame().SpawnEntityPrefab(Resource.Load(CHARACTER), world, params));
		if (!character)
		{
			Print("[AICF][SOCIAL_LOITER_TOMBSTONE] case=one-shot result=spawn passed=0");
			return;
		}
		AIControlComponent ai = character.GetAIControlComponent();
		if (ai && ai.IsAIActivated())
			ai.DeactivateAI();
		GetGame().GetCallqueue().CallLater(Check, 500, false, character);
	}

	protected static void Check(ChimeraCharacter character)
	{
		SCR_CharacterControllerComponent controller = SCR_CharacterControllerComponent.Cast(character.GetCharacterController());
		CharacterAnimationComponent animation = character.GetAnimationComponent();
		SCR_CharacterCommandHandlerComponent handler;
		if (animation)
			handler = SCR_CharacterCommandHandlerComponent.Cast(animation.GetCommandHandler());
		SCR_LoiterCustomAnimData data = SCR_LoiterCustomAnimData.CreateInstance(itemPreset: SCR_EAnimationItemID.CIGAR);
		if (!controller || !handler || !data || controller.IsLoitering())
		{
			Print("[AICF][SOCIAL_LOITER_TOMBSTONE] case=one-shot result=context passed=0");
			SCR_EntityHelper.DeleteEntityAndChildren(character);
			return;
		}

		int type = ELoiteringType.SMOKING;
		SCR_ScriptedCharacterInputContext context = controller.GetScrInputContext();
		if (!context)
		{
			Print("[AICF][SOCIAL_LOITER_TOMBSTONE] case=one-shot result=inputContext passed=0");
			SCR_EntityHelper.DeleteEntityAndChildren(character);
			return;
		}
		bool unmarked = handler.AICF_ProbeConsumeCancelledSocialStart(null, System.GetTickCount());
		controller.AICF_ProbeCancelSocialStart(type, type + 1, data);
		bool mismatched = handler.AICF_ProbeConsumeCancelledSocialStart(null, System.GetTickCount());

		controller.AICF_ProbeCancelSocialStart(type, type, data);
		bool armed = handler.AICF_ProbeHasCancelledSocialStart() && context.m_iLoiteringType < 0 && !context.m_CustomAnimData;
		if (!armed)
		{
			Print("[AICF][SOCIAL_LOITER_TOMBSTONE] case=one-shot result=notArmed passed=0");
			SCR_EntityHelper.DeleteEntityAndChildren(character);
			return;
		}
		handler.PerformStartLoitering(null);
		bool first = !handler.AICF_ProbeHasCancelledSocialStart() && !controller.IsLoitering();
		bool second = handler.AICF_ProbeConsumeCancelledSocialStart(null, System.GetTickCount());

		controller.AICF_ProbeCancelSocialStart(type, type, data);
		bool expired = handler.AICF_ProbeConsumeCancelledSocialStart(null, System.GetTickCount() + 1000);
		controller.AICF_ProbeCancelSocialStart(type, type, data);
		bool valid = handler.AICF_ProbeConsumeCancelledSocialStart(data, System.GetTickCount());
		bool clearedByValid = !handler.AICF_ProbeHasCancelledSocialStart();
		controller.AICF_ProbeCancelSocialStart(type, type, data);
		context.m_iLoiteringType = ELoiteringType.PUSHUPS;
		context.m_CustomAnimData = SCR_LoiterCustomAnimData.CreateInstance();
		bool foreign = handler.AICF_ProbeConsumeCancelledSocialStart(null, System.GetTickCount());
		context.m_iLoiteringType = -1;
		context.m_CustomAnimData = null;

		bool passed = first && !second && !expired && !valid && clearedByValid && !foreign && !unmarked && !mismatched;
		PrintFormat("[AICF][SOCIAL_LOITER_TOMBSTONE] case=one-shot first=%1 second=%2 expired=%3 valid=%4 foreign=%5 unmarked=%6 mismatched=%7 passed=%8",
			first, second, expired, valid, foreign, unmarked, mismatched, passed);
		SCR_EntityHelper.DeleteEntityAndChildren(character);
	}
}

modded class SCR_CharacterControllerComponent
{
	void AICF_ProbeCancelSocialStart(int type, int cancelType, SCR_LoiterCustomAnimData data)
	{
		SCR_ScriptedCharacterInputContext context = GetScrInputContext();
		context.m_iLoiteringType = type;
		context.m_CustomAnimData = data;
		AICF_StopSocialLoiter_Broadcast(cancelType, data);
	}
}

modded class SCR_CharacterCommandHandlerComponent
{
	bool AICF_ProbeHasCancelledSocialStart()
	{
		return m_AICFCancelledSocialController && m_AICFCancelledSocialContext;
	}

	bool AICF_ProbeConsumeCancelledSocialStart(SCR_LoiterCustomAnimData data, int now)
	{
		return AICF_ConsumeCancelledSocialStart(data, now);
	}
}

modded class SCR_BaseGameMode
{
	override protected void OnGameModeStart()
	{
		super.OnGameModeStart();
		string enabled;
		if (System.GetCLIParam("aicfSocialLoiterTombstoneProbe", enabled) && enabled == "1")
			GetGame().GetCallqueue().CallLater(AICF_SocialLoiterTombstoneProbe.Run, 300, false);
	}
}
