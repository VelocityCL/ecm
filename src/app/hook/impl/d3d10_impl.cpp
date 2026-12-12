#if KIERO_INCLUDE_D3D10

#include "d3d10_impl.h"
#include <d3d10.h>
#include "logger/logger.hpp"

typedef long(__stdcall* Present)(IDXGISwapChain*, UINT, UINT);
static Present oPresent = NULL;

long __stdcall hkPresent10(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
	static bool init = false;

	// Settings still loading: skip ECM-R work this frame and retry on the next one.
	if (!init && !global::settings_ready.load(std::memory_order_acquire))
	{
		return oPresent(pSwapChain, SyncInterval, Flags);
	}

	if (!init)
	{
		global::renderer = kiero::RenderType::Enum::D3D10;

		DXGI_SWAP_CHAIN_DESC desc;
		pSwapChain->GetDesc(&desc);

		ID3D10Device* device;
		pSwapChain->GetDevice(__uuidof(ID3D10Device), (void**)&device);

		HWND hwnd = desc.OutputWindow;

		global::hwnd = hwnd;
		logger::log_info("D3D10 first-frame runtime initialization");
		audio::init();
		input::init_overlay();

		menus::init();

		ImGui_ImplWin32_Init(hwnd);
		ImGui_ImplDX10_Init(device);

		init = true;
	}

   input::update();
	menus::prepare();
	menus::update();
	menus::present();

	return oPresent(pSwapChain, SyncInterval, Flags);
}

bool impl::d3d10::init()
{
	if (kiero::bind(8, (void**)&oPresent, hkPresent10) != kiero::Status::Success)
	{
		logger::log_error("Failed to bind DirectX 10 hook");
		MessageBoxA(nullptr, "Failed to hook DirectX 10!", "ECM", 0);
		return false;
	}
	else
	{
		logger::log_debug("DirectX 10 hook bound");
	}

	return true;
}

#endif // KIERO_INCLUDE_D3D10
