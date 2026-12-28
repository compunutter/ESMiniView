#pragma once

#include "MiniWindow.hpp"
#include "Updates.hpp"
#include "WindowCommands.hpp"

#include <EuroScopePlugIn.h>

#include <memory>
#include <string>
#include <vector>

class CESMiniViewPlugin : public EuroScopePlugIn::CPlugIn, public ESMiniView::MiniWindowHost
{
public:
	CESMiniViewPlugin();
	virtual ~CESMiniViewPlugin();

	virtual bool OnCompileCommand(const char* sCommandLine);
	virtual void OnTimer(int Counter);
	virtual void OnRadarTargetPositionUpdate(EuroScopePlugIn::CRadarTarget RadarTarget);

private:
	// MiniWindowHost
	virtual std::vector<ESMiniView::MiniWindow*> Windows();
	virtual void NewWindow(const ESMiniView::MiniWindow& beside);
	virtual void RemoveWindow(ESMiniView::MiniWindow& window);
	virtual std::string ActiveProfile();
	virtual void RefreshTraffic();
	virtual UINT TrafficDelay();
	virtual void SettingsChanged();
	virtual void Tell(const std::string& message);

	void CreateWindows();
	void RedrawAll();
	void RequestTraffic();
	void Run(const ESMiniView::WindowCommand& command);
	void Run(const ESMiniView::WindowCommand& command, ESMiniView::MiniWindow& window);
	void RunUpdate(const std::string& text);
	void TellUpdate();
	RECT PlaceFor(const RECT& wanted, const std::vector<RECT>& taken) const;

	ESMiniView::WindowSettings LoadSettings(int number);
	void SaveSettings(int number, const ESMiniView::WindowSettings& settings);
	std::vector<int> LoadNumbers();
	std::string LoadValue(const std::string& variable);
	void SaveValue(const std::string& variable, const std::string& description, const std::string& value);

	std::string m_ActiveProfile;
	HWND m_Owner = NULL;
	double m_RefreshTime = 0.0;		// ms the last traffic refresh took
	ESMiniView::UpdateCheck m_Update;
	bool m_Asked = false;			// for a new version, by command
	std::vector<std::unique_ptr<ESMiniView::MiniWindow>> m_Windows;	// sorted by number, never empty once made

	// Removed by a click on their own menu, so they are still running when they are taken
	// out. The next timer call deletes them.
	std::vector<std::unique_ptr<ESMiniView::MiniWindow>> m_Removed;
};
