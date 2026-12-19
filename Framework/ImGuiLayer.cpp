#include "ImGuiLayer.h"

#include <filesystem>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>

ImGuiLayer::~ImGuiLayer()
{
	Shutdown();
}

void ImGuiLayer::Init(HWND hWnd, ID3D11Device* device, ID3D11DeviceContext* context)
{
	if (isInitialized)
	{
		return;
	}

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	ImGui::StyleColorsDark();

	const char* fontPath = "C:/Windows/Fonts/meiryo.ttc";

	if (std::filesystem::exists(fontPath))
	{
		// 日本語の範囲には矢印（↑↓←→）が入っていない。
		// チュートリアルの看板で「S or ↓」のように書くので足す。
		// フォントを作り終えるまで範囲の配列が残っている必要があるので static
		static ImVector<ImWchar> ranges;

		if (ranges.empty())
		{
			ImFontGlyphRangesBuilder builder;
			builder.AddRanges(io.Fonts->GetGlyphRangesJapanese());

			// U+2190〜U+21FF：矢印
			static const ImWchar arrows[] = { 0x2190, 0x21FF, 0 };
			builder.AddRanges(arrows);
			builder.BuildRanges(&ranges);
		}

		io.Fonts->AddFontFromFileTTF(fontPath, 16.f, nullptr, ranges.Data);
	}
	else
	{
		io.Fonts->AddFontDefault();
	}

	ImGui_ImplWin32_Init(hWnd);
	ImGui_ImplDX11_Init(device, context);
	isInitialized = true;
}

void ImGuiLayer::Shutdown()
{
	if (!isInitialized)
	{
		return;
	}

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	isInitialized = false;
}

void ImGuiLayer::BeginFrame()
{
	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
}

void ImGuiLayer::EndFrame()
{
	ImGui::Render();
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
