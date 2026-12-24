#include "TrafficSource.hpp"

namespace ESMiniView
{
namespace
{

std::string Text(const char* text)
{
	return text == NULL ? std::string() : std::string(text);
}

TargetState StateOf(int state)
{
	switch (state)
	{
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_NOTIFIED:
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_COORDINATED: return TargetState::Notified;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_TRANSFER_TO_ME_INITIATED: return TargetState::TransferToMe;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_TRANSFER_FROM_ME_INITIATED: return TargetState::TransferFromMe;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_ASSUMED: return TargetState::Assumed;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_REDUNDANT: return TargetState::Redundant;
	default: return TargetState::NonConcerned;
	}
}

void CopyFlightPlan(const EuroScopePlugIn::CFlightPlan& plan, Target& target)
{
	target.correlated = true;
	target.state = StateOf(plan.GetState());
	target.owner = Text(plan.GetTrackingControllerId());
	target.handoffTarget = Text(plan.GetHandoffTargetControllerId());
	target.sectorIndicator = Text(plan.GetCoordinatedNextController());
	target.groundState = Text(plan.GetGroundState());
	target.cleared = plan.GetClearenceFlag();
	target.ram = plan.GetRAMFlag();
	target.clam = plan.GetCLAMFlag();
	target.entryPoint = Text(plan.GetEntryCoordinationPointName());
	target.entryAltitude = plan.GetEntryCoordinationAltitude();
	target.exitPoint = Text(plan.GetExitCoordinationPointName());
	target.exitAltitude = plan.GetExitCoordinationAltitude();
	target.clearedAltitude = plan.GetClearedAltitude();
	target.finalAltitude = plan.GetFinalAltitude();

	const EuroScopePlugIn::CFlightPlanData data = plan.GetFlightPlanData();
	target.rules = Text(data.GetPlanType());
	target.type = Text(data.GetAircraftFPType());
	target.origin = Text(data.GetOrigin());
	target.destination = Text(data.GetDestination());
	target.runway = Text(data.GetArrivalRwy());
	target.sid = Text(data.GetSidName());
	target.star = Text(data.GetStarName());
	target.wake = data.GetAircraftWtc();
	target.communication = data.GetCommunicationType();
	target.rvsm = data.IsRvsm();

	const EuroScopePlugIn::CFlightPlanControllerAssignedData assigned = plan.GetControllerAssignedData();
	target.assignedSquawk = Text(assigned.GetSquawk());
	target.assignedSpeed = assigned.GetAssignedSpeed();
	target.assignedMach = assigned.GetAssignedMach();
	target.assignedRate = assigned.GetAssignedRate();
	target.assignedHeading = assigned.GetAssignedHeading();
	target.direct = Text(assigned.GetDirectToPointName());
	target.scratch = Text(assigned.GetScratchPadString());

	// The controller's own choice of voice or text goes before the flight plan's.
	const char communication = assigned.GetCommunicationType();
	if (communication != '\0' && communication != ' ' && communication != '?')
		target.communication = communication;
}

} // namespace

Traffic CollectTraffic(EuroScopePlugIn::CPlugIn& plugin, int history)
{
	Traffic traffic;

	for (EuroScopePlugIn::CRadarTarget radar = plugin.RadarTargetSelectFirst(); radar.IsValid();
		radar = plugin.RadarTargetSelectNext(radar))
	{
		EuroScopePlugIn::CRadarTargetPositionData position = radar.GetPosition();
		if (!position.IsValid())
			continue;

		Target target;
		target.callsign = Text(radar.GetCallsign());
		target.position = { position.GetPosition().m_Latitude, position.GetPosition().m_Longitude };
		target.altitude = position.GetPressureAltitude();
		target.flightLevel = position.GetFlightLevel();
		target.verticalSpeed = radar.GetVerticalSpeed();
		target.groundSpeed = position.GetReportedGS();
		target.track = radar.GetTrackHeading();
		target.squawk = Text(position.GetSquawk());
		target.modeC = position.GetTransponderC();
		target.ident = position.GetTransponderI();
		const int flags = position.GetRadarFlags();
		target.primary = (flags & EuroScopePlugIn::RADAR_POSITION_PRIMARY) != 0;
		target.secondary = (flags & (EuroScopePlugIn::RADAR_POSITION_SECONDARY_C | EuroScopePlugIn::RADAR_POSITION_SECONDARY_S)) != 0;

		for (int i = 0; i < history; ++i)
		{
			position = radar.GetPreviousPosition(position);
			if (!position.IsValid())
				break;
			target.history.push_back({ position.GetPosition().m_Latitude, position.GetPosition().m_Longitude });
		}

		const EuroScopePlugIn::CFlightPlan plan = radar.GetCorrelatedFlightPlan();
		if (plan.IsValid())
			CopyFlightPlan(plan, target);
		traffic.push_back(std::move(target));
	}
	return traffic;
}

} // namespace ESMiniView
