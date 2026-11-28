/*
 Copyright (c) 2013-2022, Bruce Lane - All rights reserved.
 This code is intended for use with the Cinder C++ library: http://libcinder.org

 Using Cinder-Warping from Paul Houx.

 Cinder-Warping is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 Cinder-Warping is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with Cinder-Warping.  If not, see <http://www.gnu.org/licenses/>.
 */
 
#include "cinder/app/App.h"
#include "cinder/app/RendererGl.h"
#include "cinder/gl/gl.h"

// Animation
#include "VDAnimation.h"
// Session Facade
#include "VDSessionFacade.h"
// Spout (Windows only)
// TODO: Mac equivalent (Syphon server output) not implemented yet
#if defined( CINDER_MSW )
#include "CiSpoutOut.h"
#endif
// NDI (Windows only, see Cinder-NDI/cinderblock.xml's <supports os="msw"/>)
// TODO: Mac equivalent not implemented yet (same gap as Syphon server output above)
#if defined( CINDER_MSW )
#include "CinderNDISender.h"
#endif
// Uniforms
#include "VDUniforms.h"
// Params
#include "VDParams.h"
// Mix
#include "VDMix.h"

// UI
#define IMGUI_DISABLE_OBSOLETE_FUNCTIONS 1
#include "VDUI.h"
// once per exe: dedicated GPU exports, process priority, 1 ms timer
#include "VDLivePriority.h"
// imgui.h already defines this (pulled in transitively) - redefining it unconditionally
// triggers "warning C4005: redéfinition de macro" on every build
#ifndef IM_ARRAYSIZE
#define IM_ARRAYSIZE(_ARR)			((int)(sizeof(_ARR)/sizeof(*_ARR)))
#endif
using namespace ci;
using namespace ci::app;
using namespace videodromm;

class _TBOX_PREFIX_App : public App {
public:
	_TBOX_PREFIX_App();
	void cleanup() override;
	void update() override;
	void draw() override;
	void resize() override;
	void mouseMove(MouseEvent event) override;
	void mouseDown(MouseEvent event) override;
	void mouseDrag(MouseEvent event) override;
	void mouseUp(MouseEvent event) override;
	void keyDown(KeyEvent event) override;
	void keyUp(KeyEvent event) override;
	void fileDrop(FileDropEvent event) override;
private:
	// Settings
	VDSettingsRef					mVDSettings;
	// Animation
	VDAnimationRef					mVDAnimation;
	// Session
	VDSessionFacadeRef				mVDSessionFacade;
	// Mix
	VDMixRef						mVDMix;
	// Uniforms
	VDUniformsRef					mVDUniforms;
	// Params
	VDParamsRef						mVDParams;
	// UI
	VDUIRef							mVDUI;

	bool							mFadeInDelay = true;
	void							toggleCursorVisibility(bool visible);
#if defined( CINDER_MSW )
	std::unique_ptr<SpoutOut>		mSpoutOut;
	std::unique_ptr<CinderNDISender>	mNdiOut;
	std::unique_ptr<SpoutOut>		mCodeSpoutOut;
	// Spout (main output + "VDCode") and NDI senders exist only while switched on in VDUI's top
	// bar (off at startup: each sender costs a copy per frame, NDI a GPU->CPU readback)
	void							syncSenders() {
		if (mVDUI->isSpoutOutEnabled() && !mSpoutOut) {
			mSpoutOut = std::make_unique<SpoutOut>("VDUI", getWindowSize());
			mCodeSpoutOut = std::make_unique<SpoutOut>("VDCode", getWindowSize());
			// explicit name only for this extra sender: the main one keeps Spout's default (exe) name
			mCodeSpoutOut->setSenderName("VDCode");
		}
		else if (!mVDUI->isSpoutOutEnabled() && mSpoutOut) {
			mSpoutOut.reset();
			mCodeSpoutOut.reset();
		}
		if (mVDUI->isNdiOutEnabled() && !mNdiOut) mNdiOut = std::make_unique<CinderNDISender>("VDUI");
		else if (!mVDUI->isNdiOutEnabled() && mNdiOut) mNdiOut.reset();
	}

#endif
	int								mTrack = 0;
};


_TBOX_PREFIX_App::_TBOX_PREFIX_App()
{

	// Settings
	mVDSettings = VDSettings::create("VDUI");
	// Uniform
	mVDUniforms = VDUniforms::create();
	// Params
	mVDParams = VDParams::create();
	// Animation
	mVDAnimation = VDAnimation::create(mVDSettings, mVDUniforms);
	// Mix
	mVDMix = VDMix::create(mVDSettings, mVDAnimation, mVDUniforms);
	// Session
	mVDSessionFacade = VDSessionFacade::createVDSession(mVDSettings, mVDAnimation, mVDUniforms, mVDMix)
		->setUniformValue(mVDUniforms->IDISPLAYMODE, VDDisplayMode::POST)
		->setupSession()
		->setupWSClient()
		->wsConnect()
		//->setupOSCReceiver()
		//->addOSCObserver(mVDSettings->mOSCDestinationHost, mVDSettings->mOSCDestinationPort)
		->addUIObserver(mVDSettings, mVDUniforms)
		->toggleUI()
		->setUniformValue(mVDUniforms->IBPM, 160.0f)
		->setUniformValue(mVDUniforms->IMOUSEY, 0.5648f) // sos only
		->setUniformValue(mVDUniforms->IEXPOSURE, 0.965f)
		//->setUniformValue(mVDUniforms->ISOBEL, 0.999f) // mtrlvr  only 
		//->setUniformValue(mVDUniforms->ITOGGLE, 1.0f) // sos only
		->setUniformValue(mVDUniforms->IWEIGHT0, 1.0f)
		->setUniformValue(mVDUniforms->IWEIGHT1, 1.0f) // yeah tests only0.1
		->setUniformValue(mVDUniforms->IWEIGHT2, 1.0f)
		->setUniformValue(mVDUniforms->IWEIGHT3, 0.0f) // yeah tests only0.2
		->setUniformValue(mVDUniforms->IWEIGHT4, 0.0f);

	mFadeInDelay = true;
	// UI
	mVDUI = VDUI::create(mVDSettings, mVDSessionFacade, mVDUniforms);
	// Initialize ImGui context
	ImGui::Initialize();
	// VDUIParams positions/sizes are authored in logical (1x) units; scale ImGui to match
	// on Retina displays now that the window reports real device pixels.
#if defined( CINDER_MAC )
	float contentScale = getWindow()->getContentScale();
	ImGui::GetStyle().ScaleAllSizes(contentScale);
	ImGui::GetStyle().FontScaleMain = contentScale;
#endif
}

void _TBOX_PREFIX_App::toggleCursorVisibility(bool visible)
{
	if (visible)
	{
		showCursor();
	}
	else
	{
		hideCursor();
	}
}

void _TBOX_PREFIX_App::fileDrop(FileDropEvent event)
{
	mVDSessionFacade->fileDrop(event);
}

void _TBOX_PREFIX_App::mouseMove(MouseEvent event)
{
	if (mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) {
		// only the warp editor listens on the projector output (drag control points on the wall)
		if (mVDUI->getOutputWindow()->getContent() == VDOutputWindow::WARPS) {
			MouseEvent warpEvent = mVDUI->getOutputWindow()->toWarpSpace(event);
			mVDSessionFacade->handleMouseMove(warpEvent);
		}
		return;
	}
	if (!mVDSessionFacade->handleMouseMove(event)) {

	}
}

void _TBOX_PREFIX_App::mouseDown(MouseEvent event)
{
	if (mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) {
		// only the warp editor listens on the projector output (drag control points on the wall)
		if (mVDUI->getOutputWindow()->getContent() == VDOutputWindow::WARPS) {
			MouseEvent warpEvent = mVDUI->getOutputWindow()->toWarpSpace(event);
			mVDSessionFacade->handleMouseDown(warpEvent);
		}
		return;
	}

	if (!mVDSessionFacade->handleMouseDown(event)) {

	}
}

void _TBOX_PREFIX_App::mouseDrag(MouseEvent event)
{
	if (mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) {
		// only the warp editor listens on the projector output (drag control points on the wall)
		if (mVDUI->getOutputWindow()->getContent() == VDOutputWindow::WARPS) {
			MouseEvent warpEvent = mVDUI->getOutputWindow()->toWarpSpace(event);
			mVDSessionFacade->handleMouseDrag(warpEvent);
		}
		return;
	}

	if (!mVDSessionFacade->handleMouseDrag(event)) {

	}
}

void _TBOX_PREFIX_App::mouseUp(MouseEvent event)
{
	if (mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) {
		// only the warp editor listens on the projector output (drag control points on the wall)
		if (mVDUI->getOutputWindow()->getContent() == VDOutputWindow::WARPS) {
			MouseEvent warpEvent = mVDUI->getOutputWindow()->toWarpSpace(event);
			mVDSessionFacade->handleMouseUp(warpEvent);
		}
		return;
	}

	if (!mVDSessionFacade->handleMouseUp(event)) {

	}
}

void _TBOX_PREFIX_App::keyDown(KeyEvent event)
{
	// typing in an ImGui text field: the letters are shortcuts (v, t, e, g, c toggle effects since 2026-11-28) (keys on the projector output window always pass: Esc must close it)
	if (ImGui::GetIO().WantTextInput && !mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) return;
	if (mVDUI->getOutputWindow()->isOutputWindow(event.getWindow())) {
		// Esc closes the projector output; 'f' would toggle the output window's own fullscreen
		if (event.getCode() == KeyEvent::KEY_ESCAPE) {
			mVDUI->getOutputWindow()->requestClose();
			return;
		}
		if (event.getCode() == KeyEvent::KEY_f) return;
	}

	// warp editor did not handle the key, so handle it here
	if (!mVDSessionFacade->handleKeyDown(event)) {
		switch (event.getCode()) {
		case KeyEvent::KEY_F12:
			// quit the application
			quit();
			break;
		case KeyEvent::KEY_f:
			// toggle full screen
			setFullScreen(!isFullScreen());
			break;

		case KeyEvent::KEY_l:
			mVDSessionFacade->createWarp();
			break;
		}
	}
}

void _TBOX_PREFIX_App::keyUp(KeyEvent event)
{

	// let your application perform its keyUp handling here
	if (!mVDSessionFacade->handleKeyUp(event)) {
		
	}
}
void _TBOX_PREFIX_App::cleanup()
{
	CI_LOG_V("cleanup and save");
	mVDSessionFacade->saveWarps();
	mVDSettings->save();
	CI_LOG_V("quit");
}

void _TBOX_PREFIX_App::update()
{
	if (mTrack != (int)mVDSessionFacade->getUniformValue(mVDUniforms->ITRACK)) {
		//mVDSessionFacade->setUniformValue(mVDUniforms->ITIME, (float)getElapsedSeconds());
		//mVDSessionFacade->setUniformValue(mVDUniforms->ISTART, mVDUniforms->getUniformValue(mVDUniforms->ITIME));
		mVDSessionFacade->useTimeWithTempo();
		mTrack = (int)mVDSessionFacade->getUniformValue(mVDUniforms->ITRACK);
		switch (mTrack)
		{
		case 110:
			// Zoom D7
			// mVDSessionFacade->loadFolder("zoom");
			mVDSessionFacade->loadFolder("boomer");
			break;
		case 111:
			// Binary D#7
			//mVDSessionFacade->loadFolder("onezero");
			// ntb
			mVDSessionFacade->loadFolder("dd");
			break;
		case 112:
			// SOS E7
			//mVDSessionFacade->loadFolder("sos");
			mVDSessionFacade->loadFolder("fear"); // k21
			break;
		case 113:
			// HumanET F7
			mVDSessionFacade->loadFolder("spidermoon");
			
			break;
		case 114:
			// HumanET F#7
			
			mVDSessionFacade->loadFolder("julien");
			break;
		case 115:
			// HumanET G#7
			//mVDSessionFacade->loadFolder("love");
			mVDSessionFacade->loadFolder("evolution");
			break;
		case 116:
			// HumanET G7
			//mVDSessionFacade->loadFolder("green");
			mVDSessionFacade->loadFolder("sky");
			break;
		case 117:
			// HumanET A7
			//mVDSessionFacade->loadFolder("purple");
			//mVDSessionFacade->loadFolder("gali");
			mVDSessionFacade->loadFolder("lovehate");
			break;
		case 118:
			// HumanET A#7 
			//mVDSessionFacade->loadFolder("logo");
			mVDSessionFacade->loadFolder("polo");
			break;
		case 119:
			// Yeah Beauso Disco Zombification 130 B7
			//mVDSessionFacade->loadFolder("yf");
			mVDSessionFacade->loadFolder("onezero");
			break;
		case 120:
			// welcometo C8
			mVDSessionFacade->loadFolder("welcometo");
			mVDSessionFacade->setUniformValue(mVDUniforms->IWEIGHT0, 1.0f);
			mVDSessionFacade->setUniformValue(mVDUniforms->IWEIGHT1, 0.0f);
			mVDSessionFacade->setUniformValue(mVDUniforms->IWEIGHT2, 0.0f);
			mVDSessionFacade->setUniformValue(mVDUniforms->IDISPLAYMODE, VDDisplayMode::FX);
			break;
		// champo
		case 108:
			// galeriens C7
			mVDSessionFacade->loadFolder("galeriens");
			break;
		case 109:
			// guns C#7
			mVDSessionFacade->loadFolder("guns");
			break;
		case 107:
			// mission B6
			mVDSessionFacade->loadFolder("mission");
			break;
		case 106:
			// fous A#6
			mVDSessionFacade->loadFolder("fous");
			break;
		case 105:
			// google A6
			mVDSessionFacade->loadFolder("google");
			break;
		case 121:
			// C#8 glasses
			mVDSessionFacade->loadFolder("glasses");
			break;
		case 122:
			// D8 bombe
			mVDSessionFacade->loadFolder("bombe");
			break;
		case 123:
			// D#8 egyptien
			mVDSessionFacade->loadFolder("egyptien");
			break;
		case 124:
			// E8 house
			mVDSessionFacade->loadFolder("house");
			break;
		case 125:
			// F8 hejoe
			mVDSessionFacade->loadFolder("hejoe");
			break;
		case 126:
			// F#8 dream
			mVDSessionFacade->loadFolder("dream");
			break;
		case 127:
			// G8 heaven
			mVDSessionFacade->loadFolder("heaven");
			break;

		default:
			break;
		}
	}
	mVDSessionFacade->setUniformValue(mVDUniforms->IFPS, getAverageFps());
	mVDSessionFacade->update();
	// open/close requests + warps rendered at the output's resolution (main GL context)
	mVDUI->getOutputWindow()->update();
}


void _TBOX_PREFIX_App::resize()
{
	// resize() fires for every window: only the main one hosts ImGui
	if (getWindow() == getWindowIndex(0)) mVDUI->resize();
}
void _TBOX_PREFIX_App::draw()
{
#if defined( CINDER_MSW )
	syncSenders();
#endif
	// the optional projector output window (VDUI "Output" panel) goes through here too
	if (mVDUI->getOutputWindow()->isCurrent()) {
		mVDUI->getOutputWindow()->draw();
		return;
	}
	mVDUI->getOutputWindow()->applyMainWindowPacing();
	// clear the window and set the drawing color to white
	gl::clear();
	gl::color(Color::white());
	if (mFadeInDelay) {
		mVDSettings->iAlpha = 0.0f;
		if (getElapsedFrames() > 10.0) {// mVDSessionFacade->getFadeInDelay()) {
			mFadeInDelay = false;
			timeline().apply(&mVDSettings->iAlpha, 0.0f, 1.0f, 1.5f, EaseInCubic());
		}
	}
	else {
		gl::setMatricesWindow(getWindowSize());

		int m = mVDSessionFacade->getUniformValue(mVDUniforms->IDISPLAYMODE);
		ci::gl::TextureRef tex;
		if (m == VDDisplayMode::POST) {
			tex = mVDSessionFacade->buildPostFboTexture();
		}
		else if (m == VDDisplayMode::FX) {
			tex = mVDSessionFacade->buildFxFboTexture();
		}
		else if (m == VDDisplayMode::WARP) {
			// was missing entirely - VDDisplayMode::WARP (2) fell through to the "show fbo
			// index m" branch below, silently showing fbo #2 instead of the actual warped
			// output whenever "Warp" mode was selected and 3+ fbos were loaded. This is the
			// one mode meant to show the geometrically warped/projector-mapped result (with
			// resize handles when warp edit mode - the 'W' key - is also on); Post/Fx
			// deliberately show the flat, un-warped composite instead (see renderPostToFbo()/
			// renderFxToFbo()).
			tex = mVDSessionFacade->buildRenderedWarpFboTexture();
		}
		else if (m < mVDSessionFacade->getFboShaderListSize()) {
			tex = mVDSessionFacade->getFboShaderTexture(m);
		}
		if (tex) {
			gl::draw(tex, getWindowBounds());
			// the output window's "Main view" shows this same texture, drawn after this window
			mVDUI->getOutputWindow()->setMainViewTexture(tex);
#if defined( CINDER_MSW )
			if (mSpoutOut) mSpoutOut->sendTexture(tex);
			// building the ci::Surface is a GPU->CPU readback, so skip it entirely when nobody's
			// receiving rather than relying on sendSurface()'s own (later) connection check
			if (mNdiOut && mNdiOut->hasConnections()) mNdiOut->sendSurface(ci::Surface(tex->createSource()));
#endif
		}
			// ok gl::draw(mVDSession->getWarpFboTexture(), Area(0, 0, mVDSettings->mFboWidth, mVDSettings->mFboHeight));//getWindowBounds()	
	}	
#if defined( CINDER_MSW )
	// live code view: the WebApp editor's text on a transparent background, as its own Spout
	// sender so Resolume can layer it over the visuals (cleared when the editor closes); rendered
	// only when something shows it (that sender, or the output window's code overlay)
	if (mCodeSpoutOut || mVDUI->getOutputWindow()->getCodeOverlay()) {
		auto codeTex = mVDSessionFacade->buildCodeViewTexture(ivec2(mVDParams->getFboWidth(), mVDParams->getFboHeight()));
		if (mCodeSpoutOut) mCodeSpoutOut->sendTexture(codeTex);
	}
#endif
	// imgui
	if (mVDSessionFacade->showUI()) {
		mVDUI->Run("UI", (int)getAverageFps());
		if (mVDUI->isReady()) {
		}
	}
	getWindow()->setTitle(toString((int)getAverageFps()) + " fps");
}
void prepareSettings(App::Settings *settings)
{
	// live performance: this app first, the others are helpers (VDLivePriority.h)
	videodromm::applyLivePriority();
	settings->setWindowSize(1280, 720);
	settings->setHighDensityDisplayEnabled(true);
}
CINDER_APP(_TBOX_PREFIX_App, RendererGl(RendererGl::Options().msaa(8)),  prepareSettings)
