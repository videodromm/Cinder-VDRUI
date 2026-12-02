#pragma once

#if defined( _WIN32 ) && ! defined( WIN32_LEAN_AND_MEAN )
// must be defined before the first Windows header (pulled in by cinder/app/App.h) is seen,
// otherwise asio/websocketpp later in the translation unit hits "WinSock.h has already been included"
#define WIN32_LEAN_AND_MEAN
#endif
#include "cinder/app/App.h"

// UserInterface
#include "cinder/CinderImGui.h"
// Settings
#include "VDSettings.h"
// Uniforms
#include "VDUniforms.h"
// Session
#include "VDSessionFacade.h"
// UIFbos
#include "VDUIFbos.h"
// UITextures
#include "VDUITextures.h"
// UIBlend
//#include "VDUIBlend.h"
// Animation
#include "VDUIAnimation.h"
// Warps
#include "VDUIWarps.h"
// Folders
#include "VDUIFolders.h"
// Setlist
#include "VDUISetlist.h"
#include "VDVideoExport.h"
#if defined( CINDER_MSW )
// HtmlPage (WebView2, Windows-only)
#include "VDUIHtmlPage.h"
// files dragged from Explorer: hover position for highlighting, then the drop
#include "VDFileDropTarget.h"
// Spout senders from other apps, offered in the texture pool
#include "VDSpoutSources.h"
#endif
// projector output window
#include "VDOutputWindow.h"
// Params
#include "VDParams.h"
// Log
#include "VDLog.h"

using namespace ci;
using namespace ci::app;
using namespace std;

namespace videodromm
{
	// stores the pointer to the VDConsole instance
	typedef std::shared_ptr<class VDUI> VDUIRef;

	class VDUI
	{
	public:
		VDUI(VDSettingsRef aVDSettings, VDSessionFacadeRef aVDSessionFacade, VDUniformsRef aVDUniforms);
		static VDUIRef	create(VDSettingsRef aVDSettings, VDSessionFacadeRef aVDSessionFacade, VDUniformsRef aVDUniforms)
		{
			return shared_ptr<VDUI>(new VDUI(aVDSettings, aVDSessionFacade, aVDUniforms));
		}

		void Run(const char* title, unsigned int fps);
		void resize() {
			mIsResizing = true;
			// disconnect ui window and io events callbacks
			//ImGui::disconnectWindow(getWindow());
		}
		bool	isReady() { return !mIsResizing; };
		// optional projector output window, driven by the app (see VDOutputWindow.h)
		VDOutputWindowRef	getOutputWindow() { return mOutputWindow; }
		// Spout (main output + "VDCode") and NDI senders: off at startup, toggled in the top bar;
		// the app creates its senders only while these are on
		bool				isSpoutOutEnabled() const { return mSpoutOutEnabled; }
		bool				isNdiOutEnabled() const { return mNdiOutEnabled; }
	private:
		// Params
		VDParamsRef					mVDParams;
		// Settings
		VDSettingsRef				mVDSettings;
		// Session
		VDSessionFacadeRef			mVDSession;
		// Uniforms
		VDUniformsRef				mVDUniforms;
		// UIFbos
		VDUIFbosRef					mUIFbos;
		bool						showUIFbos;
		bool						mShowFbos;
		bool						mShowTextures;

		bool						mShowBlend;		
		// 		VDUIBlendRef				mUIBlend;

		// UITextures
		VDUITexturesRef				mUITextures;
		// UIAnimation
		VDUIAnimationRef			mUIAnimation;
		bool						showUIAnimation;
		
		// UIWarps
		VDUIWarpsRef				mUIWarps;
		bool						showUIWarps;
		bool						mShowWarps;

		// UIFolders
		VDUIFoldersRef				mUIFolders;
		// UISetlist
		VDUISetlistRef				mUISetlist;
		VDVideoExportRef			mVideoExport;

		// the "Panel" window: these sections, one shown at a time (2026-10-27), where Messages was
		enum PanelTab { PANEL_AUDIO, PANEL_MIDI, PANEL_TEMPO, PANEL_OSC, PANEL_WS, PANEL_OUTPUT, PANEL_COLOR, PANEL_RENDER, PANEL_MESSAGES, PANEL_FOLDERS, PANEL_SETLIST, PANEL_CODE, PANEL_EXPORT, PANEL_COUNT };
		int							mPanelTab = PANEL_MESSAGES;
		// its height, measured from its content each frame (pixels)
		float						mPanelHeight = 300.0f;
		// its width (pixels, 0 until the first frame) and the most it grows to (0: down to the fbo
		// row; dragging its bottom edge sets it, for the session); dragging: the mouse resizes it
		float						mPanelWidth = 0.0f;
		float						mPanelMaxH = 0.0f;
		bool						mPanelResizing = false;
		// its section is taller than the screen allows: show its scrollbar
		bool						mPanelSectionScrolls = false;
		// the Fps window's width (unscaled): 748 before its buttons moved to the Panel, then 540;
		// 400 fits its first line (3 previews + 2 plots) and the button rows
		static constexpr float		FPS_WINDOW_W = 400.0f;
		void						runPanel(const ci::gl::TextureRef& aExportTexture);
		void						runMessages();

#if defined( CINDER_MSW )
		// UIHtmlPage (WebView2, Windows-only)
		VDUIHtmlPageRef				mUIHtmlPage;
		bool						mShowHtmlPage;
#endif

		// live code view (Spout "VDCode") settings + preview
		void						runCodeView();

		// files dragged from Explorer (Windows): registered on the first Run(), see VDFileDropTarget.h
#if defined( CINDER_MSW )
		std::unique_ptr<VDFileDropTarget>	mFileDropTarget;
		bool						mFileDropTargetTried = false;
		VDSpoutSources				mSpoutSources;
#endif
		// Spout outputs + audio texture offered in the shared texture pool, every frame
		void						registerPoolSources();

		// projector output window settings
		VDOutputWindowRef			mOutputWindow;
		bool						mSpoutOutEnabled = false;
		bool						mNdiOutEnabled = false;
		void						runOutput();

		// imgui
		char						buf[64];
		bool						mIsResizing;
		float						color[4];
		float						backcolor[4];
		float						multx;
		float						smooth;
		bool						mouseGlobal;
		int							ctrl;
		float						contour, iVAmount, iVFallOff, iWeight0, iWeight1, iWeight2, iWeight3, iWeight4, iWeight5, iWeight6, iWeight7;

		void toggleValue(unsigned int aCtrl) {
			mVDSession->toggleValue(aCtrl);
		}
		void mToggleShowWarps() {
			mShowWarps = !mShowWarps;
		}
		void mToggleShowFbos() {
			mShowFbos = !mShowFbos;
		}
		void mToggleShowTextures() {
			mShowTextures = !mShowTextures;
		}
		void mToggleShowBlend() {
			mShowBlend = !mShowBlend;
		}
#if defined( CINDER_MSW )
		void mToggleShowHtmlPage() {
			mShowHtmlPage = !mShowHtmlPage;
			// a hidden native child window won't disappear on its own just because
			// Run() stops being called - unlike every other, pure-ImGui panel here
			mUIHtmlPage->setVisible(mShowHtmlPage);
		}
#endif
		/*void setFloatValue(unsigned int aCtrl, float aValue) {
			mVDSession->setUniformValue(aCtrl, aValue);
		}*/
		float getMinUniformValue(unsigned int aIndex) {
			return mVDSession->getMinUniformValue(aIndex);
		}
		float getMaxUniformValue(unsigned int aIndex) {
			return mVDSession->getMaxUniformValue(aIndex);
		}
		float							getFloatValue(unsigned int aCtrl) {
			return mVDSession->getUniformValue(aCtrl);
		};
	};
}