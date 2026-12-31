#include "TrafficSource.hpp"

#include <algorithm>

namespace ESMiniView
{
namespace
{

// The UK Controller Plugin keeps the stand it assigns in this box of the flight strip, where
// other plugins can find it.
const int kStandAnnotation = 3;

std::string Text(const char* text)
{
	return text == NULL ? std::string() : std::string(text);
}

TargetState StateOf(int state)
{
	switch (state)
	{
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_NOTIFIED: return TargetState::Notified;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_COORDINATED: return TargetState::Coordinated;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_TRANSFER_TO_ME_INITIATED: return TargetState::TransferToMe;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_TRANSFER_FROM_ME_INITIATED: return TargetState::TransferFromMe;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_ASSUMED: return TargetState::Assumed;
	case EuroScopePlugIn::FLIGHT_PLAN_STATE_REDUNDANT: return TargetState::Redundant;
	default: return TargetState::NonConcerned;
	}
}

void CopyFlightPlan(const EuroScopePlugIn::CFlightPlan& plan, Target& target)
{
	target.planned = true;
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
	target.departureRunway = Text(data.GetDepartureRwy());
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
	target.stand = Text(assigned.GetFlightStripAnnotation(kStandAnnotation));

	// The controller's own choice of voice or text goes before the flight plan's.
	const char communication = assigned.GetCommunicationType();
	if (communication != '\0' && communication != ' ' && communication != '?')
		target.communication = communication;
}

// Calls the given function with the airport and name of each runway that is active, and whether
// that is for departures and for arrivals.
template <typename Function>
void ForActiveRunways(EuroScopePlugIn::CPlugIn& plugin, Function function)
{
	const int kind = EuroScopePlugIn::SECTOR_ELEMENT_RUNWAY;
	for (EuroScopePlugIn::CSectorElement runway = plugin.SectorFileElementSelectFirst(kind); runway.IsValid();
		runway = plugin.SectorFileElementSelectNext(runway, kind))
	{
		for (int end = 0; end < 2; ++end)
		{
			const bool departures = runway.IsElementActive(true, end);
			const bool arrivals = runway.IsElementActive(false, end);
			if (!departures && !arrivals)
				continue;
			const std::string airport = Text(runway.GetAirportName());	// "EGKK London Gatwick"
			function(airport.substr(0, airport.find(' ')), Text(runway.GetRunwayName(end)), departures, arrivals);
		}
	}
}

} // namespace

Session CollectSession(EuroScopePlugIn::CPlugIn& plugin)
{
	Session session;
	if (plugin.GetConnectionType() != EuroScopePlugIn::CONNECTION_TYPE_NO)
	{
		const EuroScopePlugIn::CController myself = plugin.ControllerMyself();
		if (myself.IsValid())
		{
			session.callsign = Text(myself.GetCallsign());
			session.position = Text(myself.GetPositionId());
		}
		if (!session.position.empty())
			session.online.push_back(session.position);
		for (EuroScopePlugIn::CController controller = plugin.ControllerSelectFirst(); controller.IsValid();
			controller = plugin.ControllerSelectNext(controller))
			if (controller.IsController() && controller.GetPositionId() != NULL && controller.GetPositionId()[0] != '\0')
				session.online.push_back(controller.GetPositionId());
		std::sort(session.online.begin(), session.online.end());
		session.online.erase(std::unique(session.online.begin(), session.online.end()), session.online.end());
	}
	ForActiveRunways(plugin, [&](const std::string& airport, const std::string& runway, bool departures, bool arrivals)
	{
		if (departures)
			session.departures.push_back(airport + runway);
		if (arrivals)
			session.arrivals.push_back(airport + runway);
	});
	return session;
}

Traffic CollectTraffic(EuroScopePlugIn::CPlugIn& plugin, const TrafficNeeds& needs)
{
	Traffic traffic;
	if (needs.ground)
		ForActiveRunways(plugin, [&](const std::string& airport, const std::string& runway, bool, bool)
		{
			traffic.activeRunways.push_back(airport + " " + runway);
		});

	for (EuroScopePlugIn::CRadarTarget radar = plugin.RadarTargetSelectFirst(); radar.IsValid();
		radar = plugin.RadarTargetSelectNext(radar))
	{
		EuroScopePlugIn::CRadarTargetPositionData position = radar.GetPosition();
		if (!position.IsValid())
			continue;

		Target target;
		target.callsign = Text(radar.GetCallsign());
		target.systemId = Text(radar.GetSystemID());
		if (!target.systemId.empty() && target.systemId[0] == '/')
			target.systemId.erase(0, 1);
		target.position = { position.GetPosition().m_Latitude, position.GetPosition().m_Longitude };
		target.altitude = position.GetPressureAltitude();
		target.flightLevel = position.GetFlightLevel();
		target.verticalSpeed = radar.GetVerticalSpeed();
		target.groundSpeed = position.GetReportedGS();
		target.track = radar.GetTrackHeading();
		target.heading = position.GetReportedHeadingTrueNorth();
		target.squawk = Text(position.GetSquawk());
		target.modeC = position.GetTransponderC();
		target.ident = position.GetTransponderI();
		const int flags = position.GetRadarFlags();
		target.primary = (flags & EuroScopePlugIn::RADAR_POSITION_PRIMARY) != 0;
		target.secondary = (flags & (EuroScopePlugIn::RADAR_POSITION_SECONDARY_C | EuroScopePlugIn::RADAR_POSITION_SECONDARY_S)) != 0;
		target.modeS = (flags & EuroScopePlugIn::RADAR_POSITION_SECONDARY_S) != 0;
		target.age = position.GetReceivedTime();

		for (int i = 0; i < needs.history; ++i)
		{
			position = radar.GetPreviousPosition(position);
			if (!position.IsValid())
				break;
			target.history.push_back({ { position.GetPosition().m_Latitude, position.GetPosition().m_Longitude },
				static_cast<double>(position.GetReportedHeadingTrueNorth()) });
		}

		const EuroScopePlugIn::CFlightPlan plan = radar.GetCorrelatedFlightPlan();
		if (plan.IsValid())
		{
			CopyFlightPlan(plan, target);
			target.correlated = true;
			target.state = StateOf(plan.GetState());
		}
		else if (needs.ground)
		{
			const EuroScopePlugIn::CFlightPlan filed = plugin.FlightPlanSelect(radar.GetCallsign());
			if (filed.IsValid())
				CopyFlightPlan(filed, target);
		}
		traffic.targets.push_back(std::move(target));
	}
	return traffic;
}

} // namespace ESMiniView
