// OpenBFME. GPL-3.0.
//
// GameWorld::refresh_taint (S-031, S-5261): the terrain's taint mask on the terrain material. W3DTaintMask.h holds the retail facts: the texels
// (tainted land, elven wood, burning and burnt out ground) and the texture's place over the ground; terrain_common.gdshaderinc reads them as
// terrain.fxo's Taint struct does. Client only: it reads the presented snapshot's copy of the two grids, never the logic's.
// INFERENCE (S-5261): the whole texture is made again when a grid moved; retail writes the changed cells.

#include "GodotDevice/GodotGameWorld.h"

#include "GameClient/FireSetting.h"
#include "GameClient/LogicSnapshot.h"
#include "GameEngineDevice/W3DDevice/GameClient/W3DTaintMask.h"
#include "GameLogic/Object/RetailObjectWorld.h"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

using namespace godot;

namespace
{
// the terrain's one material (GodotMapTerrain.cpp gives it to every chunk): the first mesh below `node` that draws with a terrain shader
Ref<ShaderMaterial> terrainMaterial(Node *node)
{
	if (MeshInstance3D *mi = godot::Object::cast_to<MeshInstance3D>(node))
	{
		if (mi->get_mesh().is_valid() && mi->get_mesh()->get_surface_count() > 0)
		{
			const Ref<ShaderMaterial> m = mi->get_active_material(0);
			if (m.is_valid() && m->get_shader().is_valid())
			{
				const String path = m->get_shader()->get_path();
				if (path.ends_with("terrain.gdshader") || path.ends_with("terrain_low.gdshader"))
				{
					return m;
				}
			}
		}
	}
	for (int32_t i = 0; i < node->get_child_count(); ++i)
	{
		const Ref<ShaderMaterial> m = terrainMaterial(node->get_child(i));
		if (m.is_valid())
		{
			return m;
		}
	}
	return Ref<ShaderMaterial>();
}
} // namespace

void GameWorld::refresh_taint(bool force)
{
	const std::shared_ptr<const LogicSnapshot> presented = m_game->presentedSnapshot();
	if (!presented || !presented->taint || !m_world || (!force && presented->taint == m_taintViewShown))
	{
		return;
	}
	const VisionSettings &vs = m_game->visionSettings();
	const TaintView &view = *presented->taint;
	const bool enabled = vs.taintOn && view.countX > 0 && view.countY > 0; // RW 0x4E2002: Taint.IsEnabled = GameData TaintOn
	bool newTexture = false;
	if (enabled)
	{
		std::vector<std::uint32_t> texels;
		int width = 0, height = 0;
		W3DTaintMask::build(view, m_world->fireSetting().active(), (std::uint8_t)vs.taintAlpha, texels, width, height);
		PackedByteArray bytes;
		bytes.resize((int64_t)texels.size() * 4);
		W3DTaintMask::toRgba(texels, bytes.ptrw());
		const Ref<Image> image = Image::create_from_data(width, height, false, Image::FORMAT_RGBA8, bytes);
		if (m_taintTexture.is_null() || m_taintTexture->get_width() != width || m_taintTexture->get_height() != height)
		{
			m_taintTexture = ImageTexture::create_from_image(image);
			newTexture = true;
		}
		else
		{
			m_taintTexture->update(image);
		}
	}
	m_taintViewShown = presented->taint;
	if (!force && !newTexture)
	{
		return; // the material keeps the texture and its place
	}
	Node *terrain = get_node_or_null(NodePath("Terrain"));
	const Ref<ShaderMaterial> material = terrain ? terrainMaterial(terrain) : Ref<ShaderMaterial>();
	if (material.is_null())
	{
		return;
	}
	material->set_shader_parameter("taint_enabled", enabled);
	if (enabled)
	{
		// texel 0 is the border, one cell before the grid's origin
		material->set_shader_parameter("taint_mask", m_taintTexture);
		material->set_shader_parameter("taint_origin", Vector2(view.originX - view.cellSize, view.originY - view.cellSize));
		material->set_shader_parameter("taint_extent", Vector2(view.cellSize * (float)(view.countX + 2), view.cellSize * (float)(view.countY + 2)));
	}
}
