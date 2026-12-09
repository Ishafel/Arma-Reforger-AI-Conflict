class AICAI_ConflictFormationMapButton : ScriptedWidgetEventHandler
{
	protected AICF_StrategicUIController m_UI;
	protected int m_Option;
	protected bool m_ChangesShape;

	void AICAI_ConflictFormationMapButton(AICF_StrategicUIController ui, int option, bool changesShape)
	{
		m_UI = ui;
		m_Option = option;
		m_ChangesShape = changesShape;
	}

	override bool OnClick(Widget w, int x, int y, int button)
	{
		return m_UI && button == SCR_EMouseButtons.LEFT && m_UI.AICAI_ApplyFormationMapOption(m_Option, m_ChangesShape);
	}
}

modded class AICF_StrategicUIController
{
	protected Widget m_AICAI_FormationStrip;
	protected TextWidget m_AICAI_FormationStatus;
	protected ref array<Widget> m_AICAI_FormationControls = {};
	protected ref array<ref AICAI_ConflictFormationMapButton> m_AICAI_FormationHandlers = {};
	protected int m_AICAI_FormationLastSlot = -1;
	protected int m_AICAI_FormationLastQuery;

	override protected void RefreshCommandPanel()
	{
		super.RefreshCommandPanel();
		if (!m_bCommandOpen || !m_wCommandPanel)
			return;
		SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!player)
		{
			AICAI_SetFormationStripVisible(false);
			return;
		}
		int tick = System.GetTickCount();
		if (player.AICAI_HasConflictFormationAdvertisement()
			&& (m_AICAI_FormationLastSlot != m_iSelectedSlot || tick - m_AICAI_FormationLastQuery >= 1000))
		{
			player.AICAI_QueryConflictFormationCapability(m_iSelectedSlot);
			m_AICAI_FormationLastSlot = m_iSelectedSlot;
			m_AICAI_FormationLastQuery = tick;
		}
		AICAI_ConflictFormationCapability capability = player.AICAI_ReadConflictFormationCapability(m_iSelectedSlot);
		string status = player.AICAI_ReadConflictFormationUiResult(m_iSelectedSlot);
		if (!capability && status.IsEmpty())
		{
			AICAI_SetFormationStripVisible(false);
			return;
		}
		if (!m_AICAI_FormationStrip && !AICAI_CreateFormationStrip())
			return;
		AICAI_SetFormationStripVisible(true);
		m_AICAI_FormationStatus.SetText(status);
		bool pending = player.AICAI_IsConflictFormationUiPending();
		foreach (int index, Widget control : m_AICAI_FormationControls)
		{
			control.SetVisible(capability != null);
			control.SetEnabled(capability != null && !pending);
			if (!capability)
				continue;
			bool active = index <= 2 && index == capability.CurrentShape;
			if (index >= 3)
				active = index - 3 == capability.Pace;
			Color color = Color.FromSRGBA(24, 79, 105, 245);
			if (active)
				color = Color.FromSRGBA(51, 107, 79, 245);
			SetRectColor(control, color);
		}
	}

	protected bool AICAI_CreateFormationStrip()
	{
		m_AICAI_FormationStrip = CreateRect(m_wCommandPanel, 0.60, 0.087, 0.97, 0.158, Color.FromSRGBA(14, 32, 43, 230), false);
		if (!m_AICAI_FormationStrip)
			return false;
		m_AICAI_FormationStrip.SetVisible(false);
		m_AICAI_FormationStatus = CreateText(m_AICAI_FormationStrip, 0.02, 0.55, 0.98, 1, string.Empty, 12, Color.White);
		if (!m_AICAI_FormationStatus)
		{
			m_AICAI_FormationStrip.RemoveFromHierarchy();
			m_AICAI_FormationStrip = null;
			return false;
		}
		array<string> labels = {"Колонна", "Линия", "Клин", "Шаг", "Бег"};
		array<string> widgetNames = {"AICAI_FormationColumn", "AICAI_FormationLine", "AICAI_FormationWedge", "AICAI_FormationSlow", "AICAI_FormationNormal"};
		foreach (int index, string label : labels)
		{
			float left = 0.005 + index * 0.2;
			Widget control = CreateRect(m_AICAI_FormationStrip, left, 0.02, left + 0.19, 0.53, Color.FromSRGBA(24, 79, 105, 245), true);
			if (!control)
			{
				AICAI_RemoveFormationStrip();
				return false;
			}
			control.SetName(widgetNames[index]);
			CreateText(control, 0, 0, 1, 1, label, 12, Color.White, true);
			bool changesShape = index < 3;
			int option = index;
			if (!changesShape)
				option = index - 3;
			Widget input = GetRectInputWidget(control);
			if (!input)
			{
				AICAI_RemoveFormationStrip();
				return false;
			}
			AICAI_ConflictFormationMapButton handler = new AICAI_ConflictFormationMapButton(this, option, changesShape);
			input.AddHandler(handler);
			m_AICAI_FormationControls.Insert(control);
			m_AICAI_FormationHandlers.Insert(handler);
		}
		return true;
	}

	protected void AICAI_SetFormationStripVisible(bool visible)
	{
		if (!m_AICAI_FormationStrip || m_AICAI_FormationStrip.IsVisible() == visible)
			return;
		m_AICAI_FormationStrip.SetVisible(visible);
		AICAI_SizeMapOverview(visible);
	}

	protected void AICAI_SizeMapOverview(bool visible)
	{
		if (!m_wCommandOverview)
			return;
		if (visible)
			FrameSlot.SetAnchorMax(m_wCommandOverview, 0.58, 0.158);
		else
			FrameSlot.SetAnchorMax(m_wCommandOverview, 0.97, 0.158);
	}

	bool AICAI_ApplyFormationMapOption(int value, bool changesShape)
	{
		SCR_PlayerController player = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!m_bCommandOpen || !player)
			return false;
		AICAI_ConflictFormationCapability capability = player.AICAI_ReadConflictFormationCapability(m_iSelectedSlot);
		if (!capability)
			return false;
		AICAI_FormationShape shape = capability.CurrentShape;
		AICAI_MovementSpeed pace = capability.Pace;
		if (changesShape)
			shape = value;
		else
			pace = value;
		return player.AICAI_SubmitConflictFormationUi(m_iSelectedSlot, shape, pace);
	}

	protected void AICAI_RemoveFormationStrip()
	{
		if (m_AICAI_FormationStrip)
			m_AICAI_FormationStrip.RemoveFromHierarchy();
		m_AICAI_FormationStrip = null;
		m_AICAI_FormationStatus = null;
		m_AICAI_FormationControls.Clear();
		m_AICAI_FormationHandlers.Clear();
		m_AICAI_FormationLastSlot = -1;
	}

	override protected void RemoveMapUI()
	{
		AICAI_RemoveFormationStrip();
		super.RemoveMapUI();
	}
}
