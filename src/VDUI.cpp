#include "VDUI.h"
#include "VDVersion.h"

// snprintf on every platform: MSVC's sprintf_s ends the app (invalid-parameter handler) when
// the text doesn't fit the 64-char buffers, e.g. a long shader name; snprintf truncates
#ifdef sprintf_s
#undef sprintf_s
#endif
#define sprintf_s(buffer, format, ...) snprintf((buffer), sizeof(buffer), (format), ##__VA_ARGS__)

using namespace videodromm;

// this block's build and git commit, in the log files and the websocket hello (VDVersion.h)
VD_REGISTER_VERSION("Cinder-VDRUI");

VDUI::VDUI(VDSettingsRef aVDSettings, VDSessionFacadeRef aVDSession, VDUniformsRef aVDUniforms) {
	mVDSettings = aVDSettings;
	mVDSession = aVDSession;
	mVDUniforms = aVDUniforms;
	// Params
	mVDParams = VDParams::create();
	// UITextures
	mUITextures = VDUITextures::create(mVDUniforms, mVDSession);
	// UIFbos
	mUIFbos = VDUIFbos::create(mVDSettings, mVDSession, mVDUniforms);
	// UIAnimation
	mUIAnimation = VDUIAnimation::create(mVDSettings, mVDSession, mVDUniforms);

	// UIWarps
	mUIWarps = VDUIWarps::create(mVDSettings, mVDSession, mVDUniforms);
	// UIFolders
	mUIFolders = VDUIFolders::create(mVDUniforms, mVDSession);
	// UISetlist
	mUISetlist = VDUISetlist::create(mVDUniforms, mVDSession);
	// video export of the output window (VDVideoExport.h)
	mVideoExport = VDVideoExport::create(mVDUniforms, mVDSession);
	// projector output window (opened on demand from the "Output" panel)
	mOutputWindow = VDOutputWindow::create(mVDSession);
#if defined( CINDER_MSW )
	// UIHtmlPage (WebView2, Windows-only)
	mUIHtmlPage = VDUIHtmlPage::create(mVDSession);
	mShowHtmlPage = false;
#endif
	// imgui
	mouseGlobal = false;
	//mouseZ = false;
	mIsResizing = true;
	mShowWarps = false;
	mShowFbos = true;
	mShowTextures = true;
	mShowBlend = false;
}

void VDUI::registerPoolSources() {
	// the 2 Spout outputs: main output (what the main window shows) and the live code view
	if (auto mainTex = mOutputWindow->getMainViewTexture()) mVDSession->registerPoolTexture("Spout: main output", mainTex);
	if (auto codeView = mVDSession->getCodeView()) {
		if (auto codeTex = codeView->getTexture()) mVDSession->registerPoolTexture("Spout: VDCode", codeTex);
	}
	// fixed name: the audio texture's own name follows its source (line in, a file...); assigning
	// "audio" puts the fbo in audio mode (VDFboShader::assignInputTexture)
	if (auto audioTex = mVDSession->getAudioTexture()) mVDSession->registerPoolTexture("audio", audioTex);
#if defined( CINDER_MSW )
	// Spout senders from other apps: "Spout in: <sender>"
	mSpoutSources.update(mVDSession);
#endif
}

void VDUI::Run(const char* title, unsigned int fps) {
	static int currentWindowRow1 = 1;
	static int currentWindowRow2 = 0;

#if defined( CINDER_MSW )
	if (!mFileDropTargetTried) {
		mFileDropTargetTried = true;
		auto target = std::make_unique<VDFileDropTarget>();
		ci::app::WindowRef mainWindow = ci::app::getWindowIndex(0);
		target->onDrop = [this, mainWindow](const std::vector<ci::fs::path>& aFiles, const ci::ivec2& aPixels) {
			// same path as Cinder's fileDrop: VDSession::fileDrop() expects points
			float scale = mainWindow->getContentScale();
			mVDSession->fileDrop(ci::app::FileDropEvent(mainWindow, (int)(aPixels.x / scale), (int)(aPixels.y / scale), aFiles));
		};
		if (target->registerWindow((HWND)mainWindow->getNative())) mFileDropTarget = std::move(target);
		else CI_LOG_W("OLE drop target not registered: files still drop through Cinder, without hover highlight");
	}
	mVDSession->setExternalDrag(mFileDropTarget && mFileDropTarget->isDragging(), mFileDropTarget ? ci::vec2(mFileDropTarget->getPos()) : ci::vec2(0.0f));
#endif
	registerPoolSources();

	
	//ImGuiStyle& style = ImGui::GetStyle();

	if (mIsResizing) {
		mIsResizing = false;
		// set ui window and io events callbacks 
		// version 903 doesn't need init here
#if CINDER_VERSION == 902
		ImGui::connectWindow(getWindow());
		ImGui::initialize();
#endif

#pragma region style
		ImGuiStyle& style = ImGui::GetStyle();
		// seed the user-adjustable UI scale from the real display content scale; from here on it's
		// a manual slider (see "UI Scale" next to the Mic button) so it can be fine-tuned independently
		mVDUniforms->setUniformValue(mVDUniforms->IUISCALE, ci::app::getWindow()->getContentScale());
		float styleScale = mVDUniforms->getUniformValue(mVDUniforms->IUISCALE);
		// our theme variables
		style.WindowRounding = 8 * styleScale;
		style.WindowPadding = ImVec2(3 * styleScale, 3 * styleScale);
		style.FramePadding = ImVec2(2 * styleScale, 2 * styleScale);
		style.FrameRounding = 6 * styleScale;
		style.ItemSpacing = ImVec2(3 * styleScale, 3 * styleScale);
		style.ItemInnerSpacing = ImVec2(3 * styleScale, 3 * styleScale);
		//style.WindowMinSize = ImVec2(mVDParams->getPreviewFboWidth(), mVDParams->getPreviewFboHeight());
		style.WindowMinSize = ImVec2(mVDParams->getUISmallPreviewW() * styleScale, mVDParams->getUISmallPreviewH() * styleScale);
		style.Alpha = 0.65f;

		style.Colors[ImGuiCol_Text] = ImVec4(0.90f, 0.90f, 0.90f, 1.00f);
		style.Colors[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.60f, 0.60f, 1.00f);
		style.Colors[ImGuiCol_WindowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.70f);
		style.Colors[ImGuiCol_PopupBg] = ImVec4(0.05f, 0.05f, 0.10f, 0.90f);
		style.Colors[ImGuiCol_Border] = ImVec4(0.70f, 0.70f, 0.70f, 0.65f);
		style.Colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
		style.Colors[ImGuiCol_FrameBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.30f);
		style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.90f, 0.80f, 0.80f, 0.40f);
		style.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.90f, 0.65f, 0.65f, 0.45f);
		style.Colors[ImGuiCol_TitleBg] = ImVec4(0.27f, 0.27f, 0.54f, 0.83f);
		style.Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.40f, 0.40f, 0.80f, 0.20f);
		style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.32f, 0.32f, 0.63f, 0.87f);
		style.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.40f, 0.40f, 0.55f, 0.80f);
		style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.20f, 0.25f, 0.30f, 0.60f);
		style.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.40f, 0.40f, 0.80f, 0.30f);
		style.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.40f, 0.80f, 0.40f);
		style.Colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.80f, 0.50f, 0.50f, 0.40f);
		style.Colors[ImGuiCol_CheckMark] = ImVec4(0.90f, 0.90f, 0.90f, 0.50f);
		style.Colors[ImGuiCol_SliderGrab] = ImVec4(1.00f, 1.00f, 1.00f, 0.30f);
		style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.80f, 0.50f, 0.50f, 1.00f);
		style.Colors[ImGuiCol_Button] = ImVec4(0.67f, 0.40f, 0.40f, 0.60f);
		style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.67f, 0.40f, 0.40f, 1.00f);
		style.Colors[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.50f, 0.50f, 1.00f);
		style.Colors[ImGuiCol_Header] = ImVec4(0.40f, 0.40f, 0.90f, 0.45f);
		style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.45f, 0.45f, 0.90f, 0.80f);
		style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.53f, 0.53f, 0.87f, 0.80f);
		style.Colors[ImGuiCol_ResizeGrip] = ImVec4(1.00f, 1.00f, 1.00f, 0.30f);
		style.Colors[ImGuiCol_ResizeGripHovered] = ImVec4(1.00f, 1.00f, 1.00f, 0.60f);
		style.Colors[ImGuiCol_ResizeGripActive] = ImVec4(1.00f, 1.00f, 1.00f, 0.90f);
		style.Colors[ImGuiCol_PlotLines] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
		style.Colors[ImGuiCol_PlotLinesHovered] = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
		style.Colors[ImGuiCol_PlotHistogram] = ImVec4(0.90f, 0.70f, 0.00f, 1.00f);
		style.Colors[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.60f, 0.00f, 1.00f);
		style.Colors[ImGuiCol_TextSelectedBg] = ImVec4(0.00f, 0.00f, 1.00f, 0.35f);
		// style.Colors[ImGuiCol_ModalWindowDarkening] = ImVec4(0.20f, 0.20f, 0.20f, 0.35f);

#pragma endregion style
	}
#pragma region menu
	/*if (ImGui::BeginMainMenuBar()) {

		if (ImGui::BeginMenu("Options"))
		{
			ImGui::DragFloat("Global Alpha", &style.Alpha, 0.005f, 0.20f, 1.0f, "%.2f");
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}
	*/
#pragma endregion menu
	float uiScale = mVDUniforms->getUniformValue(mVDUniforms->IUISCALE);
	// Center panel
	ImGui::SetNextWindowSize(ImVec2(FPS_WINDOW_W * uiScale, mVDParams->getUILargePreviewH() * uiScale), ImGuiCond_Once);
	ImGui::SetNextWindowPos(ImVec2(mVDParams->getUIXPosCol1() * uiScale, mVDParams->getUIYPosRow1() * uiScale), ImGuiCond_Once);

	sprintf_s(buf, " Fps %c %d ###fps", "|/-\\"[(int)(ImGui::GetTime() / 0.25f) & 3], fps);
	ImGui::Begin(buf, NULL, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
	{
		// line 1
		ImGui::PushItemWidth(mVDParams->getPreviewFboWidth() * uiScale);
		ImGui::Image(mVDSession->buildPostFboTexture(), ivec2(mVDParams->getPreviewFboWidth() * uiScale, mVDParams->getPreviewFboHeight() * uiScale));
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Post");
		ImGui::SameLine();
		ImGui::Image(mVDSession->buildRenderedWarpFboTexture(), ivec2(mVDParams->getPreviewFboWidth() * uiScale, mVDParams->getPreviewFboHeight() * uiScale));
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Warp");
		ImGui::SameLine();
		ImGui::Image(mVDSession->buildFxFboTexture(), ivec2(mVDParams->getPreviewFboWidth() * uiScale, mVDParams->getPreviewFboHeight() * uiScale));
		// the Fx ray march only runs when shown: hovering this thumbnail refreshes it (it no longer renders every 100 frames)
		if (ImGui::IsItemHovered()) { mVDSession->requestFxPreview(); ImGui::SetTooltip("Fx (refreshed while hovered, in Fx mode or when a warp shows it)"); }

		ImGui::SameLine();

		// tempo
		static ImVector<float> tempoValues; if (tempoValues.empty()) { tempoValues.resize(40); memset(&tempoValues.front(), 0, tempoValues.size() * sizeof(float)); }
		static int tempoValues_offset = 0;
		static float tRefresh_time = -1.0f + 1.0f / 20.0f;
		if (ImGui::GetTime() > tRefresh_time)
		{
			tRefresh_time = ImGui::GetTime();
			tempoValues[tempoValues_offset] = mVDSession->getUniformValue(mVDUniforms->ITEMPOTIME);
			tempoValues_offset = (tempoValues_offset + 1) % tempoValues.size();
		}

		if (mVDSession->getUniformValue(mVDUniforms->ITEMPOTIME) < 0.1) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0, 0, 1));
		ImGui::PlotLines("T", &tempoValues.front(), (int)tempoValues.size(), tempoValues_offset, toString(int(mVDSession->getUniformValue(mVDUniforms->IBPM))).c_str(), 0.0f, 0.6f, ImVec2(0, 30));
		if (mVDSession->getUniformValue(mVDUniforms->ITEMPOTIME) < 0.1) ImGui::PopStyleColor();
		ImGui::SameLine();


		// fps
		static ImVector<float> fpsValues; if (fpsValues.empty()) { fpsValues.resize(100); memset(&fpsValues.front(), 0, fpsValues.size() * sizeof(float)); }
		static int fpsValues_offset = 0;
		static float refresh_time = -1.0f + 1.0f / 6.0f;
		if (ImGui::GetTime() > refresh_time)
		{
			refresh_time = ImGui::GetTime();
			fpsValues[fpsValues_offset] = fps;
			fpsValues_offset = (fpsValues_offset + 1) % fpsValues.size();
		}
		if (fps < 24.0) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0, 0, 1));
		sprintf_s(buf, "%d", fps);
		ImGui::PlotLines("F", &fpsValues.front(), (int)fpsValues.size(), fpsValues_offset, buf, 0.0f, 100.0f, ImVec2(0, 30));
		if (fps < 24.0) ImGui::PopStyleColor();
		// GPU time per render stage (studies/mixette-fx.md step 0): the baseline before changing the chain
		ImGui::TextDisabled("%s", mVDSession->getGpuTimesText().c_str());
		// program chain (studies/mixette-fx.md): the post effects reach every output; off = the old routing, to fall back
		{
			bool chain = mVDSession->getProgramChain();
			if (ImGui::Checkbox("Effects on every output##programchain", &chain)) mVDSession->setProgramChain(chain);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("On: fbos -> mixette -> post effects = the program, shown by Mix mode, the warps (Mix input) and Fx.\nOff: the old routing, effects only in Post mode, warps on the raw mix.");
		}
		// audio spectrum, max volume and gain (AX): in the "audio" texture pane (VDUITextures)

		int hue = 0;
		// Done in UIAnimation
		// ImGui::SameLine();
		//(mVDSession->getUseLineIn()) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		//// audio preferred
		//if (ImGui::Button("Mic")) {
		//	mVDSession->toggleUseLineIn();
		//}
		//ImGui::PopStyleColor(1);

		// the UI scale slider (IUISCALE) is in the Panel's Render section (VDUIAnimation::RunRender)
		#if defined( _DEBUG )
			// file logging is opt-in at runtime (see VDLog::setFileLoggingEnabled()) rather than
			// always-on for the whole debug session - only ever meaningful in a debug build at all,
			// so the button itself doesn't even exist in release. Toggling it on starts three fresh,
			// session-timestamped files in <repos>/logs/ (everything, warnings+, errors+) instead of
			// the previous single file that rotated at midnight and could mix multiple runs together.
			ImGui::SameLine();
			bool fileLogging = VDLog::isFileLoggingEnabled();
			if (ImGui::Checkbox("FileLog", &fileLogging)) {
				VDLog::setFileLoggingEnabled(fileLogging);
			}
			// debug
			ImGui::SameLine();
			ctrl = mVDUniforms->IDEBUG;
			(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
			if (ImGui::Button("Dbg")) {
				toggleValue(ctrl);
			}
			ImGui::PopStyleColor(3);
		#endif
		hue++;
		//ImGui::SameLine();


		// "Warp++" (create a new warp) moved into the Warps panel itself(VDUIWarps.cpp) - this
		// button only shows/hides that panel
		ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Warps")) {
			mToggleShowWarps();
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Fbos")) {
			mToggleShowFbos();
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Tex")) {
			mToggleShowTextures();
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Blend")) {
			mToggleShowBlend();
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		
#if defined( CINDER_MSW )
		ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Web")) {
			mToggleShowHtmlPage();
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();
		// Spout / NDI senders: green while on (off at startup: each costs per frame)
		auto senderButton = [](const char* aLabel, bool& aOn, const char* aTip) {
			if (aOn) ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor(0, 140, 0, 255));
			if (ImGui::Button(aLabel)) aOn = !aOn;
			if (aOn) ImGui::PopStyleColor(1);
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", aTip);
		};
		senderButton(mSpoutOutEnabled ? "Spout on" : "Spout off", mSpoutOutEnabled, "Spout senders: main output and VDCode (for Resolume)");
		ImGui::SameLine();
		senderButton(mNdiOutEnabled ? "NDI on" : "NDI off", mNdiOutEnabled, "NDI sender \"VDUI\" (frames only go out while a receiver is connected)");
		ImGui::SameLine();
#endif


		// Audio, Midi, Tempo, OSC, Websocket, Output, Folders, Setlist, Code and Export are sections
		// of the "Panel" window now (runPanel), not buttons here; the display modes follow on this line
		
		/*
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.9f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.9f, 0.8f, 0.8f));

		if (ImGui::Button("Auto Layout")) {
			mVDSession->toggleAutoLayout();
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Auto Layout for render window");

		// Auto Layout for render window
		if (mVDSession->isAutoLayout()) {
			ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(0.9f, 1.0f, 0.5f));
		}
		else {
			ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(0.0f, 0.1f, 0.1f));
			// render window width
			static int rw = mVDSettings->mRenderWidth;
			if (ImGui::SliderInt("rdr w", &rw, 640, 4080))
			{
				//mVDSession->setRenderWidth(rw);
				mVDSettings->mRenderWidth = rw;
			}
			ImGui::SameLine();
			// render window height
			static int rh = mVDSettings->mRenderHeight;
			if (ImGui::SliderInt("rdr h", &rh, 480, 1280))
			{
				//mVDSession->setRenderHeight(rh);
				mVDSettings->mRenderHeight = rh;
			}
		}
		ImGui::PopStyleColor(3);
		ImGui::SameLine();
*/


		/*
		ImGui::SameLine();
		ctrl = mVDUniforms->IFLIPPOSTH;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("FlipPostH")) {
			toggleValue(ctrl);
		}
		ImGui::PopStyleColor(3);

		ImGui::Text(" Fp %dx%d F %dx%d", mVDParams->getPreviewFboWidth(), mVDParams->getPreviewFboHeight(), mVDParams->getFboWidth(), mVDParams->getFboHeight());
		ImGui::SameLine();*/
		
		// line 3
		for (unsigned int m = 0; m < mVDSession->getModesCount(); m++) {
			ImGui::SameLine();
			sprintf_s(buf, "%s##mode", mVDSession->getModeName(m).c_str());
			if (mVDSession->getUniformValue(mVDUniforms->IDISPLAYMODE) == m) {
				ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(m / 16.0f, 1.0f, 0.5f));
			}
			else {
				ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(m / 16.0f, 0.1f, 0.1f));
			}
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(m / 16.0f, 0.7f, 0.7f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(m / 16.0f, 0.8f, 0.8f));
			if (ImGui::Button(buf)) mVDSession->setUniformValue(mVDUniforms->IDISPLAYMODE, m);
			sprintf_s(buf, "Set mode to %s (F%u)", mVDSession->getModeName(m).c_str(), m + 1); // F1 Fx, F2 Post, F3 Warp (VDKeyboard)
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", buf);
			ImGui::PopStyleColor(3);
		}
		ctrl = mVDUniforms->IGLITCH;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Glitch")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Glitch (hold Y)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ctrl = mVDUniforms->IGREYSCALE;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Greyscale")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Greyscale (G)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ctrl = mVDUniforms->ITOGGLE;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Toggle")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle: iToggle, switches the vignette shape in post.glsl (T; hold O)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		ctrl = mVDUniforms->IINVERT;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Invert")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Invert (hold I)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();


		// iVignette
		ctrl = mVDUniforms->IVIGNETTE;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Vignette")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Vignette (V)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		// iClear
		ctrl = mVDUniforms->ICLEAR;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Clear")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear: clear the fbos to black before rendering; off, shaders with alpha < 1 leave trails (C)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		// iEdge
		ctrl = mVDUniforms->IEDGE;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("Edge")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Edge: moving the render (iRenderXYX/Y) repeats the border pixels as lines; off: black (E)");
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();
		/*
		// iflipv
		ctrl = mVDUniforms->IFLIPV;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("FlipV")) {
			toggleValue(ctrl);
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();

		// ifliph
		ctrl = mVDUniforms->IFLIPH;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("FlipH")) {
			toggleValue(ctrl);
		}
		ImGui::PopStyleColor(3);
		hue++;
		ImGui::SameLine();
		*/
		// post flip		
		ctrl = mVDUniforms->IFLIPPOSTV;
		(getFloatValue(ctrl)) ? ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(hue / 16.0f, 1.0f, 0.5f)) : ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(hue / 16.0f, 0.7f, 0.7f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(hue / 16.0f, 0.8f, 0.8f));
		if (ImGui::Button("FlipV")) {
			toggleValue(ctrl);
		}
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("FlipV: vertical flip of Post, Fx and the warps (uniform iFlipPostV)");
		ImGui::PopStyleColor(3);
		hue++;
		// cursor follow (2026-11-28): only for a folder whose mix.json names a window ("cursorfollow")
		{
			const std::string followWindow = mVDSession->getCursorFollowWindow();
			if (!followWindow.empty()) {
				ImGui::SameLine();
				const bool on = mVDSession->isCursorFollowing();
				const bool found = mVDSession->isCursorFollowWindowFound();
				// green: following; orange: on but the window isn't found (not open, minimized)
				ImGui::PushStyleColor(ImGuiCol_Button, on ? (found ? (ImVec4)ImColor::HSV(0.33f, 1.0f, 0.5f) : (ImVec4)ImColor::HSV(0.08f, 1.0f, 0.6f)) : (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(0.33f, 0.7f, 0.7f));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(0.33f, 0.8f, 0.8f));
				if (ImGui::Button("Cursor")) mVDSession->setCursorFollow(!on);
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cursor: the mouse over the window \"%s\" drives iMouse (xy cursor in fbo pixels, z click pulse, w button)%s",
					followWindow.c_str(), on && !found ? "\nWindow not found: open it, not minimized" : "");
				ImGui::PopStyleColor(3);
			}
		}
		//ImGui::SameLine();
		// midi preferred - Midi Learn now lives in the "Midi" panel itself (VDUIAnimation.cpp),
		// not here; this button only starts up the MIDI subsystem
		/*  if( ! mVDSession->isMidiSetup() ) {
			ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(1.0f, 0.1f, 0.1f));
			sprintf_s(buf, "Midi");
			if (ImGui::Button(buf)) mVDSession->setupMidi();
			ImGui::PopStyleColor(1);
		} */
		// five short lines, for the narrow window (FPS_WINDOW_W)
		ImGui::Text(" Main %dx%d  Render window %dx%d", mVDSettings->mMainWindowWidth, mVDSettings->mMainWindowHeight, mVDSettings->mRenderWidth, mVDSettings->mRenderHeight);
		ImGui::Text(" Clic %d  Pos: %.1f,%.1f", ImGui::GetIO().MouseDown[0], ImGui::GetIO().MousePos.x, ImGui::GetIO().MousePos.y);
		ImGui::Text(" Time %.2f  TStart %.2f  Factor %.2f  Delta %.2f", mVDSession->getUniformValue(mVDUniforms->ITIME), mVDSession->getUniformValue(mVDUniforms->ISTART),
			mVDSession->getUniformValue(mVDUniforms->ITIMEFACTOR), mVDSession->getUniformValue(mVDUniforms->IDELTATIME));
		ImGui::Text(" Beat %.0f  Bar %.0f  BStart %.0f  Bb %.0f", mVDSession->getUniformValue(mVDUniforms->IBEAT), mVDSession->getUniformValue(mVDUniforms->IBAR),
			mVDSession->getUniformValue(mVDUniforms->IBARSTART), mVDSession->getUniformValue(mVDUniforms->IBARBEAT));
		ImGui::Text(" %s (%.0f)  BPM %.0f", mVDSession->getTrackName().c_str(), mVDSession->getUniformValue(mVDUniforms->ITRACK), mVDSession->getUniformValue(mVDUniforms->IBPM));

		//ImGui::SameLine();
		//sprintf_s(buf, "%s", mVDSession->getTrackName().c_str());
		//ImGui::Text("Trk %s %.2f", mVDSettings->mTrackName.c_str(), mVDSettings->liveMeter);
		//ImGui::Text(" ", mVDSession->getTrackName());

/*
		const float spacing = 4;
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, spacing));

		ImGui::PushID("fbomixes");
		for (unsigned int m = 0; m < mVDSession->getFboShaderListSize(); m++)
		{
			if (m > 0) ImGui::SameLine();
			ctrl = mVDUniforms->IWEIGHT0 + m;
			float iWeight = mVDSession->getUniformValue(ctrl);
			ImGui::PushID(m);

			ImGui::PushStyleColor(ImGuiCol_FrameBg, (ImVec4)ImColor::HSV(m / 16.0f, 0.5f, 0.5f));
			ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, (ImVec4)ImColor::HSV(m / 16.0f, 0.6f, 0.5f));
			ImGui::PushStyleColor(ImGuiCol_FrameBgActive, (ImVec4)ImColor::HSV(m / 16.0f, 0.7f, 0.5f));
			ImGui::PushStyleColor(ImGuiCol_SliderGrab, (ImVec4)ImColor::HSV(m / 16.0f, 0.9f, 0.9f));
			ImGui::Image(mVDSession->buildFboRenderedTexture(m), ivec2(mVDParams->getPreviewFboWidth() * uiScale, mVDParams->getPreviewFboHeight() * uiScale));

			ImGui::SameLine();
			if (ImGui::VSliderFloat("##v", ImVec2(28 * uiScale, 80 * uiScale), &iWeight, 0.0f, 1.0f, ""))
			{
				setFloatValue(ctrl, iWeight);
			};
			if (ImGui::IsItemActive() || ImGui::IsItemHovered())
				ImGui::SetTooltip("%.3f", iWeight);
			ImGui::PopStyleColor(4);
			ImGui::PopID();
		}
		ImGui::PopID();
		ImGui::PopStyleVar();*/

		ImGui::PopItemWidth();
	}
	ImGui::End();

	mUIAnimation->Run("Animation");
	/*switch (currentWindowRow1) {
	case 0:

		break;
	case 1:
		// Animation
		mUIAnimation->Run("Animation");
		break;
	case 2:
		// Mouse
		mUIMouse->Run("Mouse");
		break;
	case 3:
		// Render
		mUIRender->Run("Render");
		// Blend
		mUIBlend->Run("Blend");
		break;
	case 4:
		// Audio
		mUIAudio->Run("Audio");
		break;
	case 5:
		// Color
		mUIColor->Run("Color");
		break;
	case 6:
		// Osc
		mUIOsc->Run("Osc");
		break;
	case 7:
		// SocketIO
		mUISocketIO->Run("SocketIO");
		break;
	case 8:
		// Midi
		mUIMidi->Run("Midi");
		break;
	}
	mVDSession->blendRenderEnable(currentWindowRow1 == 3);*/
	// Warps
	if (mShowWarps) {
		mUIWarps->Run("Warps");
	}
	// Fbos
	if (mShowFbos) {
		mUIFbos->Run("Fbos");
	}
	// textures
	if (mShowTextures) {
		mUITextures->Run("Textures");
	}
	// video export: recording runs whether its section is shown or not
	ci::gl::TextureRef exportTexture = mOutputWindow->getExportTexture();
	mVideoExport->update(exportTexture);
	// the sections, one at a time, where Messages was
	runPanel(exportTexture);
#if defined( CINDER_MSW )
	// HtmlPage (WebView2)
	if (mShowHtmlPage) {
		mUIHtmlPage->Run("WebApp");
	}
#endif
	// an image/video drop no fbo pane claimed (Fbos panel hidden, or dropped elsewhere):
	// image -> shared texture pool, video -> new fbo, paused
	mVDSession->flushPendingTextureDrop();
	// blendmodes
	/*if (mShowBlend) {
		mUIBlend->Run("BlendModes");
	}*/

	// Shaders
	//mUIShaders->Run("Shaders");


}

void VDUI::runCodeView() {
	VDCodeViewRef codeView = mVDSession->getCodeView();
	if (!codeView) {
		ImGui::TextUnformatted("No code view");
		return;
	}
	{
		// two controls per line (2026-11-29): each one half the width, its label included
		const ImGuiStyle& codeStyle = ImGui::GetStyle();
		const float codeHalf = (ImGui::GetContentRegionAvail().x - codeStyle.ItemSpacing.x) * 0.5f;
		const float codeCol2 = ImGui::GetCursorPosX() + codeHalf + codeStyle.ItemSpacing.x;
		auto half = [&](const char* label) {
			ImGui::SetNextItemWidth(std::max(40.0f, codeHalf - ImGui::CalcTextSize(label, NULL, true).x - codeStyle.ItemInnerSpacing.x));
		};
		// GLSL and Strudel state on one line, the description as a (?) tooltip
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("WebApp GLSL and Strudel editor text, sent as the transparent Spout sender \"VDCode\".");
		ImGui::SameLine();
		ImGui::Text("GLSL: %s, %d lines", codeView->isActive(VDCodeView::LANG_GLSL) ? "editor open" : "waiting", codeView->getLineCount(VDCodeView::LANG_GLSL));
		ImGui::SameLine(codeCol2);
		ImGui::Text("Strudel: %s, %d lines", codeView->isActive(VDCodeView::LANG_STRUDEL) ? "editor open" : "waiting", codeView->getLineCount(VDCodeView::LANG_STRUDEL));
		int layout = codeView->getLayout();
		const char* layouts[] = { "Side by side", "Stacked" };
		half("Both shown");
		if (ImGui::Combo("Both shown", &layout, layouts, IM_ARRAYSIZE(layouts))) codeView->setLayout(layout);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("When both editors are open: GLSL left / Strudel right, or GLSL top / Strudel bottom");
		ImGui::SameLine(codeCol2);
		float fontSize = codeView->getFontSize();
		half("Font size");
		if (ImGui::SliderFloat("Font size", &fontSize, 12.0f, 96.0f, "%.0f")) codeView->setFontSize(fontSize);
		float backgroundAlpha = codeView->getBackgroundAlpha();
		half("Background");
		if (ImGui::SliderFloat("Background", &backgroundAlpha, 0.0f, 1.0f)) codeView->setBackgroundAlpha(backgroundAlpha);
		ImGui::SameLine(codeCol2);
		bool shadow = codeView->getShadow();
		if (ImGui::Checkbox("Shadow", &shadow)) codeView->setShadow(shadow);
		ImGui::SameLine();
		bool lineNumbers = codeView->getLineNumbers();
		if (ImGui::Checkbox("Line numbers", &lineNumbers)) codeView->setLineNumbers(lineNumbers);
		ImGui::SameLine();
		bool premultiplied = codeView->getPremultiplied();
		if (ImGui::Checkbox("Premultiplied", &premultiplied)) codeView->setPremultiplied(premultiplied);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle if glyph edges show dark or bright fringes in Resolume");
		int lineStyle = codeView->getCurrentLineStyle();
		const char* lineStyles[] = { "Line fill", "Line border", "Cursor only", "Line number" };
		half("Current line style");
		if (ImGui::Combo("Current line style", &lineStyle, lineStyles, IM_ARRAYSIZE(lineStyles))) codeView->setCurrentLineStyle(lineStyle);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Border and Line number use at least 50%% opacity of the colour.\nLine number falls back to Line fill when line numbers are hidden.");
		ImGui::SameLine(codeCol2);
		ci::ColorA lineColor = codeView->getCurrentLineColor();
		half("Current line");
		if (ImGui::ColorEdit4("Current line", &lineColor.r, ImGuiColorEditFlags_AlphaBar)) codeView->setCurrentLineColor(lineColor);

		// placement on the projector output window (its on/off and opacity are in the Output panel)
		ImGui::Separator();
		ImGui::TextUnformatted("Output window overlay");
		ImGui::SameLine();
		bool codeOverlay = mOutputWindow->getCodeOverlay();
		if (ImGui::Checkbox("Show on output", &codeOverlay)) mOutputWindow->setCodeOverlay(codeOverlay);
		ImGui::SameLine();
		ci::vec2 overlayPos = mOutputWindow->getCodeOverlayPosition();
		if (ImGui::Button("Left")) { overlayPos.x = 0.0f; mOutputWindow->setCodeOverlayPosition(overlayPos); mOutputWindow->saveSettings(); }
		ImGui::SameLine();
		if (ImGui::Button("Center")) { overlayPos.x = 0.5f; mOutputWindow->setCodeOverlayPosition(overlayPos); mOutputWindow->saveSettings(); }
		ImGui::SameLine();
		if (ImGui::Button("Right")) { overlayPos.x = 1.0f; mOutputWindow->setCodeOverlayPosition(overlayPos); mOutputWindow->saveSettings(); }
		// Horizontal / Vertical / Size / Opacity on one line, a quarter each with short labels
		// (the full names are in the tooltips)
		const float codeQuarter = (ImGui::GetContentRegionAvail().x - 3.0f * codeStyle.ItemSpacing.x) * 0.25f;
		auto quarter = [&](const char* label) {
			ImGui::SetNextItemWidth(std::max(30.0f, codeQuarter - ImGui::CalcTextSize(label, NULL, true).x - codeStyle.ItemInnerSpacing.x));
		};
		quarter("H");
		if (ImGui::SliderFloat("H##codeoverlay", &overlayPos.x, 0.0f, 1.0f, "%.2f")) mOutputWindow->setCodeOverlayPosition(overlayPos);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Horizontal: 0 = left edge, 0.5 = centred, 1 = right edge");
		if (ImGui::IsItemDeactivatedAfterEdit()) mOutputWindow->saveSettings();
		ImGui::SameLine();
		quarter("V");
		if (ImGui::SliderFloat("V##codeoverlay", &overlayPos.y, 0.0f, 1.0f, "%.2f")) mOutputWindow->setCodeOverlayPosition(overlayPos);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Vertical: 0 = top edge, 0.5 = centred, 1 = bottom edge");
		if (ImGui::IsItemDeactivatedAfterEdit()) mOutputWindow->saveSettings();
		ImGui::SameLine();
		float overlaySize = mOutputWindow->getCodeOverlaySize();
		quarter("Size");
		if (ImGui::SliderFloat("Size##codeoverlay", &overlaySize, 0.1f, 1.0f, "%.2f")) mOutputWindow->setCodeOverlaySize(overlaySize);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Size: 1 = the output window's full height (aspect ratio kept)");
		if (ImGui::IsItemDeactivatedAfterEdit()) mOutputWindow->saveSettings();
		ImGui::SameLine();
		float overlayOpacity = mOutputWindow->getCodeOverlayOpacity();
		quarter("Op");
		if (ImGui::SliderFloat("Op##codeviewoverlay", &overlayOpacity, 0.0f, 1.0f, "%.2f")) mOutputWindow->setCodeOverlayOpacity(overlayOpacity);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Opacity on the output window");
		if (ImGui::IsItemDeactivatedAfterEdit()) mOutputWindow->saveSettings();

		if (auto tex = codeView->getTexture()) {
			// at most 200 high: sized from the width alone, the preview's height followed any
			// scrollbar of the Panel, which then came and went (flicker)
			const float uiScale = mVDUniforms->getUniformValue(mVDUniforms->IUISCALE);
			const float aspect = tex->getHeight() / (float)tex->getWidth();
			const float h = std::min(ImGui::GetContentRegionAvail().x * aspect, 200.0f * uiScale);
			ImGui::Image(tex, ImVec2(h / aspect, h));
		}
	}
}

void VDUI::runOutput() {
	{
		bool open = mOutputWindow->isOpen();
		if (ImGui::Button(open ? "Close output window" : "Open output window")) {
			if (open) mOutputWindow->requestClose();
			else mOutputWindow->requestOpen();
		}
		ImGui::SameLine();
		ImGui::TextUnformatted(mOutputWindow->getStatus().c_str());

		ImGui::Separator();
		// the long explanations in "(?)" tooltips (2026-11-29): wrapped, they made the Panel overlap the fbos
		ImGui::TextUnformatted("Displays");
		ImGui::SameLine();
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Several projectors: select them all, the window spans them");
		// on the "Displays" line, numbered without the word "Display" (2026-11-29)
		for (size_t i = 0; i < mOutputWindow->getDisplayCount(); i++) {
			bool selected = mOutputWindow->isDisplaySelected(i);
			std::string label = mOutputWindow->getDisplayLabel(i);
			if (label.rfind("Display ", 0) == 0) label = label.substr(8);
			ImGui::SameLine();
			if (ImGui::Checkbox(label.c_str(), &selected)) mOutputWindow->setDisplaySelected(i, selected);
		}
		ci::Area span = mOutputWindow->getSpanBounds();
		ImGui::Text("Output size: %dx%d", span.getWidth(), span.getHeight());
		if (mOutputWindow->hasSpanGaps()) {
			ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "Selected displays don't form one rectangle: the window also covers the gaps");
		}

		ImGui::Separator();
		int content = mOutputWindow->getContent();
		if (ImGui::RadioButton("Main view", content == VDOutputWindow::MAIN_VIEW)) mOutputWindow->setContent(VDOutputWindow::MAIN_VIEW);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Same image as the main window (Post/Fx/Warp/fbo display mode), stretched");
		ImGui::SameLine();
		if (ImGui::RadioButton("Warps (projection mapping)", content == VDOutputWindow::WARPS)) mOutputWindow->setContent(VDOutputWindow::WARPS);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cinder-Warping meshes rendered at the output's own resolution.\nOne warp per projector for a multi-projector span; 'W' toggles edit mode,\ncontrol points can be dragged directly on the output window.");
		if (content == VDOutputWindow::WARPS) {
			ImGui::SameLine();
			ImGui::TextDisabled("(?)");
			if (ImGui::IsItemHovered()) ImGui::SetTooltip("Each warp shows its own input (Mix, Post, Fx or an fbo): set it in the Warps panel.");
		}

		ImGui::Separator();
		bool codeOverlay = mOutputWindow->getCodeOverlay();
		if (ImGui::Checkbox("Code overlay", &codeOverlay)) mOutputWindow->setCodeOverlay(codeOverlay);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("The WebApp editor's code (same image as the \"VDCode\" Spout sender) over the output,\nposition, size and style it in the \"Code\" panel.");
		ImGui::SameLine();
		float codeOpacity = mOutputWindow->getCodeOverlayOpacity();
		if (ImGui::SliderFloat("Opacity##codeoverlay", &codeOpacity, 0.0f, 1.0f)) mOutputWindow->setCodeOverlayOpacity(codeOpacity);
		if (ImGui::IsItemDeactivatedAfterEdit()) mOutputWindow->saveSettings();

		ImGui::Separator();
		bool pace = mOutputWindow->getPaceByVsync();
		if (ImGui::Checkbox("Pace by projector vsync", &pace)) mOutputWindow->setPaceByVsync(pace);
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Recommended: vsync on the output only, off on this window,\nframe-rate timer disabled while the output is open");
		ImGui::SameLine();
		bool onTop = mOutputWindow->getAlwaysOnTop();
		if (ImGui::Checkbox("Always on top", &onTop)) mOutputWindow->setAlwaysOnTop(onTop);
		ImGui::SameLine();
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered()) ImGui::SetTooltip("Spout to Resolume keeps running either way. Esc on the output window closes it.");
	}
}

void VDUI::runMessages() {
	{
		// websockets first, then the last error (2026-11-29)
		if (ImGui::Button("WS"))
		{
			mVDSession->wsConnect();
		}
		if (mVDSession->isWSClientConnected())
		{
			ImGui::SameLine();
			if (ImGui::Button("Ping")) { mVDSession->wsPing(); }
		}
		ImGui::SameLine();
		if (ImGui::Button("Clear")) {
			mVDSettings->setMsg("");
			mVDSettings->setErrorMsg("");
			// TODO mVDSettings->mMidiMsg = ""; mVDSession->setmi("");

			mVDSettings->mSocketIOMsg = "";
			mVDSession->setOSCMsg("");
			//mVDSettings->mShaderMsg = "";
		}
		ImGui::SameLine();
		ImGui::Text("%s", mVDSession->getWSMsg().c_str());
		ImGui::TextColored(ImColor(255, 0, 0), "Last error %s", mVDSettings->getErrorMsg().c_str());

		ImGui::TextColored(ImColor(200, 200, 0), "Msg %s", mVDSettings->getMsg().c_str());
		int ec = mVDSession->getErrorCode();
		if (ec > 0) {
			switch (ec)
			{
			case 1:
				ImGui::TextColored(ImColor(255, 0, 0), "Set Uniform max=0");
				break;
			case 2:
				ImGui::TextColored(ImColor(255, 0, 0), "Set Uniform value out of bounds");
				break;
			case 3:
				ImGui::TextColored(ImColor(255, 0, 0), "Uniform value not set");
				break;
			default:
				ImGui::TextColored(ImColor(0, 255, 0), "Code %d", ec);
				break;
			}
		}
		//ImGui::TextWrapped("Shader: %s", mVDSettings->mShaderMsg.c_str());
		ImGui::TextWrapped("Midi %s", mVDSession->getMidiMsg().c_str());

		// OSC
		ImGui::TextWrapped("OSC %s", mVDSession->getOSCMsg().c_str());
	}
}

// Audio, Midi, Tempo, OSC, Websocket, Output, Color, Render, Messages, Folders, Setlist, Code and
// Export in one window, one at a time (2026-10-27): before, each was its own window or toolbar
// toggle, and Audio/Midi/Tempo/OSC/Websocket opened on top of "Animation".
// Right of the Fps window, as wide as the width it gave up (748 -> 540) plus Messages' old 420,
// kept when the Fps window narrowed again (FPS_WINDOW_W); its height follows the shown section, up
// to the screen's bottom (then the section scrolls). The width stays resizable.
void VDUI::runPanel(const ci::gl::TextureRef& aExportTexture) {
	const float uiScale = mVDUniforms->getUniformValue(mVDUniforms->IUISCALE);
	const float margin = (float)mVDParams->getUIMargin();
	const float x = mVDParams->getUIXPosCol1() + FPS_WINDOW_W + margin;
	const float w = mVDParams->getUIXPosCol3() + 420.0f - (mVDParams->getUIXPosCol1() + 540.0f + margin);
	// 2026-11-29: its height follows the section up to a limit (the fbo row's top, or what dragging
	// its bottom edge set), not down to the screen's bottom: Audio, Midi, Code, Output covered the fbos
	const float minH = ImGui::GetFrameHeightWithSpacing() * 6.0f;
	if (mPanelWidth <= 0.0f) mPanelWidth = w * uiScale;
	mPanelHeight = std::max(mPanelHeight, minH);
	// the size measured last frame, except while the mouse resizes it
	if (!mPanelResizing) ImGui::SetNextWindowSize(ImVec2(mPanelWidth, mPanelHeight), ImGuiCond_Always);
	ImGui::SetNextWindowPos(ImVec2(x * uiScale, mVDParams->getUIYPosRow1() * uiScale), ImGuiCond_Once);
	ImGui::SetNextWindowSizeConstraints(ImVec2(200.0f * uiScale, minH), ImVec2(FLT_MAX, FLT_MAX));
	// never a scrollbar of its own: its height follows the content a frame late, so a growing section
	// overflowed it for a frame, and that scrollbar narrowed everything (the Code pane flickered)
	ImGui::Begin(" Panel", NULL, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	{
		// resized by the mouse: a size other than the one asked for, mouse down; its height becomes the limit
		const ImVec2 size = ImGui::GetWindowSize();
		const bool sizeChanged = std::fabs(size.x - mPanelWidth) > 0.5f || std::fabs(size.y - mPanelHeight) > 0.5f;
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			if (sizeChanged) {
				mPanelResizing = true;
				if (std::fabs(size.y - mPanelHeight) > 0.5f) mPanelMaxH = size.y;
			}
		}
		else mPanelResizing = false;
		mPanelWidth = size.x;
		// room down to the screen's bottom, wherever the window was moved
		const float screenRoom = ImGui::GetIO().DisplaySize.y - ImGui::GetWindowPos().y - margin * uiScale;
		// the limit: the one dragged, else down to the fbo row (or the screen's bottom when moved below it)
		float room = mPanelMaxH;
		if (room <= 0.0f) {
			room = (mVDParams->getUIYPosRow2() - margin) * uiScale - ImGui::GetWindowPos().y;
			if (room < minH * 1.5f) room = screenRoom;
		}
		room = std::max(minH, std::min(room, screenRoom));
		if (mPanelResizing) room = size.y;
		static const char* labels[PANEL_COUNT] = { "Audio", "Midi", "Tempo", "OSC", "WS", "Output", "Color", "Render", "Messages", "Folders", "Setlist", "Code", "Export" };
		const VDVideoExport::State exportState = mVideoExport->getState();
		const ImGuiStyle& style = ImGui::GetStyle();
		// section buttons, wrapping to the window's width
		const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
		for (int i = 0; i < PANEL_COUNT; i++) {
			const char* label = labels[i];
			if (i == PANEL_EXPORT && exportState == VDVideoExport::RECORDING) label = "REC";
			if (i > 0) {
				const float w = ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f;
				if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + w <= right) ImGui::SameLine();
			}
			// the shown section bright; Output green while its window is open, Export red while
			// recording and orange while armed, whatever section is shown
			float h = i / 16.0f, sat = i == mPanelTab ? 1.0f : 0.35f, val = i == mPanelTab ? 0.55f : 0.25f;
			if (i == PANEL_OUTPUT && mOutputWindow->isOpen()) { h = 0.33f; sat = 1.0f; }
			if (i == PANEL_EXPORT && exportState == VDVideoExport::RECORDING) { h = 0.0f; sat = 1.0f; val = 0.8f; }
			if (i == PANEL_EXPORT && exportState == VDVideoExport::ARMED) { h = 0.08f; sat = 1.0f; }
			ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(h, sat, val));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(h, 0.7f, 0.7f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(h, 0.8f, 0.8f));
			snprintf(buf, sizeof(buf), "%s##panel%d", label, i);
			if (ImGui::Button(buf)) mPanelTab = i;
			ImGui::PopStyleColor(3);
		}
		ImGui::Separator();

		// the section, as tall as its content, scrolling once the window reaches its limit
		const float sectionMax = std::max(60.0f * uiScale, room - ImGui::GetCursorPosY() - style.WindowPadding.y);
		ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, sectionMax));
		// no scrollbar unless the section was taller than the room last frame: the auto height lags a
		// frame, and a scrollbar coming and going changed the width, so wrapped text (Output) and the
		// width-sized preview (Code) changed height, and the scrollbar flickered
		ImGui::BeginChild("##panelsection", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY, mPanelSectionScrolls ? 0 : ImGuiWindowFlags_NoScrollbar);
		switch (mPanelTab) {
		case PANEL_AUDIO: mUIAnimation->RunAudio(); break;
		case PANEL_MIDI: mUIAnimation->RunMidi(); break;
		case PANEL_TEMPO: mUIAnimation->RunTempo(); break;
		case PANEL_OSC: mUIAnimation->RunOSC(); break;
		case PANEL_WS: mUIAnimation->RunWebsocket(); break;
		case PANEL_OUTPUT: runOutput(); break;
		case PANEL_COLOR: mUIAnimation->RunColor(); break;
		case PANEL_RENDER: mUIAnimation->RunRender(); break;
		case PANEL_MESSAGES: runMessages(); break;
		case PANEL_FOLDERS: mUIFolders->RunContent(); break;
		case PANEL_SETLIST: mUISetlist->RunContent(); break;
		case PANEL_CODE: runCodeView(); break;
		case PANEL_EXPORT: mVideoExport->RunContent(aExportTexture, mOutputWindow->isShowingWarps() ? "output window (warps)" : "main view"); break;
		}
		// on when it overflows, off only once it fits with two lines to spare (no back and forth)
		const float sectionContent = ImGui::GetCursorPosY() - style.ItemSpacing.y + style.WindowPadding.y;
		if (sectionContent > sectionMax + 1.0f) mPanelSectionScrolls = true;
		else if (sectionContent < sectionMax - 2.0f * ImGui::GetTextLineHeightWithSpacing()) mPanelSectionScrolls = false;
		ImGui::EndChild();
		// next frame's height: down to here (title bar included), within the limit; while dragging, the
		// mouse's (so the window doesn't fight it)
		mPanelHeight = mPanelResizing ? size.y : std::max(minH, std::min(ImGui::GetCursorPosY() - style.ItemSpacing.y + style.WindowPadding.y, room));
	}
	ImGui::End();
}
