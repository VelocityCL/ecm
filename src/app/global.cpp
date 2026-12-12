#include "global.hpp"

std::atomic_bool global::shutdown{ false };
HMODULE global::self;
bool global::sys_init = false;
game_t global::game = game_t::UNIVERSAL;
bool global::hide = true;
HWND global::hwnd;
kiero::RenderType::Enum global::renderer;
std::atomic_bool global::renderer_callback_seen{ false };
std::atomic_bool global::settings_ready{ false };
std::atomic<long long> global::attach_tick_ms{ 0 };
GameFlowState global::state = GameFlowState::None;

std::vector<std::string> global::game_bins
{
	"SPEED.exe",	//NFSU
	"SPEED2.exe",	//NFSU2
	"NFSC.exe",		//NFSC
};
