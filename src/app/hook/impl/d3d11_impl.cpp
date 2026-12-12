#if KIERO_INCLUDE_D3D11

#include "d3d11_impl.h"
#include <d3d11.h>
#include "logger/logger.hpp"

typedef long(__stdcall* Present)(IDXGISwapChain*, UINT, UINT);
static Present oPresent = NULL;

long __stdcall hkPresent11(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags)
{
	static bool init = false;

	// Settings still loading: skip ECM-R work this frame and retry on the next one.
	if (!init && !global::settings_ready.load(std::memory_order_acquire))
	{
		return oPresent(pSwapChain, SyncInterval, Flags);
	}

	if (!init)
	{
		global::renderer = kiero::RenderType::Enum::D3D11;

		DXGI_SWAP_CHAIN_DESC desc;
		pSwapChain->GetDesc(&desc);

		ID3D11Device* device;
		pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&device);

		ID3D11DeviceContext* context;
		device->GetImmediateContext(&context);

		HWND hwnd = desc.OutputWindow;

		global::hwnd = hwnd;
		logger::log_info("D3D11 first-frame runtime initialization");
		audio::init();
		input::init_overlay();

		menus::init();

		ImGui_ImplWin32_Init(hwnd);
		ImGui_ImplDX11_Init(device, context);

		init = true;
	}

   input::update();
	menus::prepare();
	menus::update();
	menus::present();

	return oPresent(pSwapChain, SyncInterval, Flags);
}

bool impl::d3d11::init()
{
	if (kiero::bind(8, (void**)&oPresent, hkPresent11) != kiero::Status::Success)
	{
		logger::log_error("Failed to bind DirectX 11 hook");
		MessageBoxA(nullptr, "Failed to hook DirectX 11!", "ECM", 0);
		return false;
	}
	else
	{
		logger::log_debug("DirectX 11 hook bound");
	}

	return true;
}

#endif // KIERO_INCLUDE_D3D11
