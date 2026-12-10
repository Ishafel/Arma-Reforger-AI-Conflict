// The mode settles the roster and removes the exact native waypoint before handing over movement.
// Opening then registers the roster and 005 bindings. No locomotion starts until the mode issues the assignment.
class AICAI_ConflictFormationBinding : Managed
{
	protected SCR_AIGroup m_Group;
	protected AICF_GroupSlot m_Slot;
	protected SCR_CampaignFaction m_Faction;
	protected AICAI_ScenarioGroupAuthority m_Authority;
	protected AICAI_OrderController m_Orders;
	protected ref AICAI_ScenarioGroupLocomotion m_Permit;
	protected ref AICAI_FormationController m_Formation;
	protected ref array<ChimeraCharacter> m_Members = {};
	protected int m_Epoch, m_Generation;
	protected bool m_Closed;

	static AICAI_ConflictFormationBinding Open(AICF_GroupSlot slot, SCR_CampaignFaction faction, int epoch,
		AICAI_ScenarioGroupAuthority authority, AICAI_OrderController orders)
	{
		array<ChimeraCharacter> roster = {};
		if (!orders || !authority || epoch <= 0 || !AICAI_ConflictFormationRoster.Collect(slot, faction, roster))
			return null;
		SCR_AIGroup group = slot.GetGroup();
		int generation = slot.GetSpawnGeneration();
		if (!authority.IsCurrent(group, epoch, generation) || AICAI_ScenarioGroupLocomotion.UsesGroup(group))
			return null;
		foreach (ChimeraCharacter bot : roster)
		{
			if (orders.IsAttached(bot) || orders.HasDifferentOrder(bot, 0) || AICAI_MovementController.IsReservedFor(bot))
				return null;
		}
		AICAI_ConflictFormationBinding binding = new AICAI_ConflictFormationBinding();
		binding.m_Group = group;
		binding.m_Slot = slot;
		binding.m_Faction = faction;
		binding.m_Authority = authority;
		binding.m_Orders = orders;
		binding.m_Epoch = epoch;
		binding.m_Generation = generation;
		binding.m_Permit = AICAI_ScenarioGroupLocomotion.Register(group, epoch, generation, roster, authority);
		if (!binding.m_Permit)
			return null;
		binding.m_Formation = new AICAI_FormationController(orders, AICAI_FormationOrderUpdate.Scenario);
		if (!binding.m_Formation.SetCommander(orders.ScenarioIssuer()))
		{
			binding.Close();
			return null;
		}
		foreach (ChimeraCharacter bot : roster)
		{
			if (orders.Attach(bot, binding.m_Permit) != AICAI_OrderRequestResult.Accepted)
			{
				binding.Close();
				return null;
			}
			binding.m_Members.Insert(bot);
			if (!binding.m_Formation.Attach(bot))
			{
				binding.Close();
				return null;
			}
		}
		return binding;
	}

	bool IsCurrent()
	{
		if (m_Closed || !m_Permit || !m_Group || !m_Authority || !m_Authority.IsCurrent(m_Group, m_Epoch, m_Generation))
			return false;
		array<ChimeraCharacter> roster = {};
		if (!AICAI_ConflictFormationRoster.Collect(m_Slot, m_Faction, roster) || roster.Count() != m_Members.Count())
			return false;
		foreach (int index, ChimeraCharacter bot : roster)
		{
			if (bot != m_Members[index] || !m_Permit.Allows(bot, AICAI_MovementAdapter.FindAgent(bot)))
				return false;
		}
		return true;
	}

	AICAI_FormationController GetFormation() { return m_Formation; }
	AICAI_OrderIssuer GetCommander() { return m_Orders.ScenarioIssuer(); }

	AICAI_OrderIssuer ResolvePlayer(SCR_PlayerController player)
	{
		if (!IsCurrent())
			return null;
		return AICAI_ConflictFormationRequestHandler.ResolvePermittedIssuer(player, m_Orders, m_Group, m_Members);
	}

	void Close()
	{
		if (m_Closed)
			return;
		m_Closed = true;
		if (m_Formation)
			m_Formation.Shutdown();
		foreach (ChimeraCharacter bot : m_Members)
			m_Orders.Detach(bot);
		m_Members.Clear();
		if (m_Permit)
			AICAI_ScenarioGroupLocomotion.Release(m_Group, m_Epoch, m_Generation, m_Permit);
		m_Permit = null;
		m_Formation = null;
	}
}
