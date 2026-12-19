#include "Sampler.h"

Sampler::Sampler(Renderer& renderer, UINT slot) : slot(slot)
{
	D3D11_SAMPLER_DESC sd = {};
	sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
	// WRAP：UV が 1 を超えたら画像を繰り返す（タイリング用）
	sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;

	GetDevice(renderer)->CreateSamplerState(&sd, &pSampler);
}

void Sampler::Bind(Renderer& renderer)
{
	GetContext(renderer)->PSSetSamplers(slot, 1, pSampler.GetAddressOf());
}
