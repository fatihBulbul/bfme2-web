// OpenBFME. GPL-3.0. Godot shadow-map coverage, with a SAGE-style gamma-space multiplier.
// DONOR: ZH W3DVolumetricShadowManager::renderStencilShadows uses DESTCOLOR / ZERO with the map's shadow RGB.
// This composite for RotWK shadow maps is an inference (S-3304), not a port of its stencil volumes.
global uniform vec4 w3d_shadow; // RGB multiplier; w: an active shadow light is present
varying vec3 v_shadow_color; // fragment -> light, in retail gamma space

vec3 shadow_to_linear(vec3 c) {
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

vec3 shadow_to_gamma(vec3 c) {
	c = max(c, vec3(0.0));
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

// The OpenGL renderer (the browser) decodes ALBEDO and EMISSION from sRGB itself (gles3 scene.glsl: albedo = srgb_to_linear(albedo), emission likewise) and
// takes DIFFUSE_LIGHT as linear; Forward+ takes all three as linear. A linear share handed over in ALBEDO / EMISSION is therefore encoded for OpenGL first.
// Without an overlay the shares are exactly 1 and 0, which both curves keep, so the two pow() run only on the pixels of a ring, a cursor or an unshadowed
// surface. OUTPUT_IS_SRGB is a constant (false in Forward+: the branch compiles away).
#define OBJECT_SHADOW_HAND_OVER if (OUTPUT_IS_SRGB && (ALBEDO.r < 1.0 || any(greaterThan(EMISSION, vec3(0.0))))) { ALBEDO = shadow_to_gamma(ALBEDO); EMISSION = shadow_to_gamma(EMISSION); }

vec3 object_shadow_light(float coverage) {
	return shadow_to_linear(v_shadow_color * mix(w3d_shadow.rgb, vec3(1.0), coverage));
}
