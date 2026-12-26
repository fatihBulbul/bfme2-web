// OpenBFME. GPL-3.0.
// See GodotDevice/GodotGameWorld.h.
//
// Client-side model prewarm and the S-029 fade warm-up. This translation unit is
// excluded from the simulation audit (tools/sim/sim_policy.json): it builds W3D
// models/textures/materials and keeps them in the draw cache, reads the logic's
// templates and objects, and never writes simulation state. It uses wall-clock
// timing for load reports and wave pacing, which is presentation-only.

#include "GodotDevice/GodotGameWorld.h"
#include "GodotDevice/GodotFXPlayer.h"
#include "GodotDevice/WebFileBridge.h"
#include "GodotDevice/GodotPrewarmPolicy.h"
#include "GodotDevice/GodotRetailFileSystem.h"
#include "GodotDevice/GodotTiming.h"
#include "GodotDevice/GodotW3DInstancer.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/AsciiString.h"
#include "Common/BfmeGame.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameClient/CameraSettings.h"
#include "GameClient/ControlBarCommands.h"
#include "GameClient/MapUtil.h"
#include "GameClient/ParticleTexture.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/TerrainTypes.h"
#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DModelDraw.h"
#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DTreeDraw.h"
#include "GameEngineDevice/W3DDevice/GameClient/HouseColor.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Map/CastleTemplates.h"
#include "GameLogic/Module/CastleModules.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Object/Object.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "Libraries/WWVegas/WW3D2/textureloader.h"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace godot
{

namespace
{
String toGodot(const std::string &s)
{
	return String::utf8(s.c_str(), (int64_t)s.size());
}

std::string toNative(const String &s)
{
	CharString utf8 = s.utf8();
	return std::string(utf8.get_data(), (size_t)utf8.length());
}

std::string houseOptions(const HouseColorParams &p)
{
	char opt[96];
	std::snprintf(opt, sizeof(opt), "#%d&%d&%d&%d", p.kind, (int)p.colors[0], (int)p.colors[1], (int)p.colors[2]);
	return opt;
}

// the live animated path's key: "#<model>#<kind>&<c0>&<c1>&<c2><swap suffix>"
std::string animatedColoredKey(const std::string &model, const std::vector<TextureSwap> &swaps, const HouseColorParams &p)
{
	return "#" + model + houseOptions(p) + W3DInstancer::Texture_Swap_Suffix(swaps);
}

// the live static path's key: "<model><swap suffix>#palette&<kind>&<c0>&<c1>&<c2>"
std::string staticColoredKey(const std::string &model, const std::vector<TextureSwap> &swaps, const HouseColorParams &p)
{
	return model + W3DInstancer::Texture_Swap_Suffix(swaps) + "#palette&" + std::to_string(p.kind) + "&" + std::to_string(p.colors[0]) + "&" +
		std::to_string(p.colors[1]) + "&" + std::to_string(p.colors[2]);
}

std::string prewarmJobKey(const std::string &model, const std::vector<TextureSwap> &swaps, const HouseColorParams &color)
{
	return color.kind > 0 ? staticColoredKey(model, swaps, color) : model + W3DInstancer::Texture_Swap_Suffix(swaps);
}

double nowMs()
{
	return timing::nowMs();
}

W3DInstancer *instancerOf(uint64_t id)
{
	if (id == 0 || !UtilityFunctions::is_instance_id_valid(id))
	{
		return nullptr;
	}
	return Object::cast_to<W3DInstancer>(UtilityFunctions::instance_from_id(id));
}

// The mapped images' texture files by lower-cased image name (Data\INI\MappedImages), read by the two lines that matter; the HUD's own collection is
// not there yet when the first match is prepared.
std::map<std::string, std::string> mappedImageTextures(ArchiveFileSystem &fs)
{
	std::map<std::string, std::string> out;
	FilenameList files;
	fs.getFileListInDirectory("", "data\\ini\\mappedimages\\", "*.ini", files, true);
	for (const std::string &file : files)
	{
		std::vector<std::uint8_t> bytes;
		if (!fs.readFile(file, bytes, nullptr)) continue;
		std::istringstream text(std::string(bytes.begin(), bytes.end()));
		std::string line, name;
		while (std::getline(text, line))
		{
			std::istringstream words(line);
			std::string key, value;
			words >> key >> value;
			if (value == "=") words >> value;
			key = AsciiStringUtil::lowered(key);
			if (key == "mappedimage") name = AsciiStringUtil::lowered(value);
			else if (key == "texture" && !name.empty() && !value.empty()) out[name] = value;
		}
	}
	return out;
}

std::string relativeWebArchivePath(const std::string &archivePath)
{
	std::string s = archivePath;
	for (char &c : s)
	{
		if (c == '\\') c = '/';
	}
	const std::string prefix = std::string(WebFileBridge::kWebMountPoint) + "/";
	if (s.size() > prefix.size() && s.compare(0, prefix.size(), prefix) == 0)
	{
		return s.substr(prefix.size());
	}
	while (!s.empty() && s.front() == '/')
	{
		s.erase(s.begin());
	}
	return s;
}

void scanW3dChunksForAssets(const uint8_t *data, size_t size, std::set<std::string> &outTextures, std::set<std::string> &outHierarchies, int depth = 0)
{
	if (!data || size < 8 || depth > 12)
	{
		return;
	}
	size_t pos = 0;
	while (pos + 8 <= size)
	{
		const uint32_t chunkType = (uint32_t)data[pos] | ((uint32_t)data[pos + 1] << 8) | ((uint32_t)data[pos + 2] << 16) | ((uint32_t)data[pos + 3] << 24);
		const uint32_t rawSize = (uint32_t)data[pos + 4] | ((uint32_t)data[pos + 5] << 8) | ((uint32_t)data[pos + 6] << 16) | ((uint32_t)data[pos + 7] << 24);
		const bool isContainer = (rawSize & 0x80000000u) != 0;
		const uint32_t payloadSize = rawSize & 0x7FFFFFFFu;
		pos += 8;
		if (payloadSize > size - pos)
		{
			break;
		}
		if (isContainer)
		{
			scanW3dChunksForAssets(data + pos, payloadSize, outTextures, outHierarchies, depth + 1);
		}
		else if (chunkType == 0x00000032u && payloadSize > 1) // W3D_CHUNK_TEXTURE_NAME
		{
			size_t len = 0;
			while (len < payloadSize && data[pos + len] != 0) ++len;
			if (len > 0)
			{
				outTextures.insert(std::string(reinterpret_cast<const char *>(data + pos), len));
			}
		}
		else if (chunkType == 0x00000053u && payloadSize > 12) // W3D_CHUNK_SHADER_MATERIAL_PROPERTY (type, name length, name, value length, value): type 1 is a texture
		{
			const auto rd32 = [&](size_t at) {
				return (uint32_t)data[at] | ((uint32_t)data[at + 1] << 8) | ((uint32_t)data[at + 2] << 16) | ((uint32_t)data[at + 3] << 24);
			};
			const uint32_t nameLen = rd32(pos + 4);
			if (rd32(pos) == 1u && nameLen <= payloadSize - 12)
			{
				const size_t valueAt = pos + 12 + nameLen;
				const uint32_t valueLen = rd32(pos + 8 + nameLen);
				if (valueLen <= pos + payloadSize - valueAt)
				{
					size_t len = 0;
					while (len < valueLen && data[valueAt + len] != 0) ++len;
					if (len > 0)
					{
						outTextures.insert(std::string(reinterpret_cast<const char *>(data + valueAt), len));
					}
				}
			}
		}
		else if (chunkType == 0x00000701u && payloadSize >= 40) // W3D_CHUNK_HLOD_HEADER (version[4], lodCount[4], name[16], hierarchyName[16])
		{
			size_t len = 0;
			while (len < 16 && data[pos + 24 + len] != 0) ++len;
			if (len > 0)
			{
				outHierarchies.insert(std::string(reinterpret_cast<const char *>(data + pos + 24), len));
			}
		}
		pos += payloadSize;
	}
}
} // namespace

// `full` (after the match has started, downloaded in the background): every condition state and animation of everything the match's
// factions can build. Otherwise only what the load and the first seconds of the match read.
Dictionary GameWorld::collect_match_prefetch_spec(bool full)
{
	Dictionary out;
	Array ranges;
	out["ranges"] = ranges;
	out["label"] = String();
	m_matchPrefetchW3ds.clear();
	if (!WebFileBridge::isRemoteStreaming() || !m_start || m_fs.is_null() || !m_world)
	{
		return out;
	}
	ArchiveFileSystem *fs = m_fs->archive_fs();
	if (!fs)
	{
		return out;
	}
	const auto worldContext = m_world->enterContext();
	const bool flatLayout = isBfme1Data(*fs);

	std::map<std::string, int> seenVirtualPaths; // path -> its place in `located`, -1 when it is in no archive
	struct LocatedRange
	{
		std::string archive;
		uint32_t offset;
		uint32_t size;
		int tier;
	};
	std::vector<LocatedRange> located;
	// how soon the match needs a file (the background download's order): the depth of its template below the starting base; damage states and
	// weather variants come after all of those
	int tier = 0;
	auto addVirtualFile = [&](const std::string &vpath, bool isW3d) {
		if (vpath.empty()) return;
		const std::string low = AsciiStringUtil::lowered(vpath);
		const auto seen = seenVirtualPaths.emplace(low, -1);
		if (!seen.second)
		{
			if (seen.first->second >= 0) located[(size_t)seen.first->second].tier = std::min(located[(size_t)seen.first->second].tier, tier);
			return;
		}
		ArchivedFileInfo info;
		if (!fs->locateFile(vpath, info) || info.m_size == 0) return;
		const std::string rel = relativeWebArchivePath(info.m_archiveFilename);
		if (rel.empty()) return;
		seen.first->second = (int)located.size();
		located.push_back({ rel, info.m_offset, info.m_size, tier });
		if (isW3d)
		{
			m_matchPrefetchW3ds.push_back(vpath);
		}
	};
	auto addW3dName = [&](const std::string &name) {
		if (name.empty() || AsciiStringUtil::compareNoCase(name, "None") == 0) return;
		addVirtualFile(W3D_Asset_Path(name, flatLayout), true);
	};
	auto addTextureName = [&](const std::string &name) {
		if (name.empty() || AsciiStringUtil::compareNoCase(name, "None") == 0) return;
		const TextureResolution res = Resolve_Packed_W3D_Texture(name, [&](const std::string &p) { return fs->doesFileExist(p); }, flatLayout);
		for (const std::string &p : res.Tried)
		{
			if (fs->doesFileExist(p))
			{
				addVirtualFile(p, false);
				break;
			}
		}
	};

	// 1. Collect templates with depth:
	//   depth 0 = map objects + starting fortress/units/markers (needed at frame 1)
	//   depth 1 = tier-1 buildables from starting fortress/builders (opening build order)
	// Endgame heroes, deep upgrades, and damaged/rubble/snow condition variants stream silently
	// in the background OPFS preloader while the match runs, keeping LoadScreen prefetch fast
	// even on slow 10-20 Mbps connections (well below the 60s multiplayer startup silence window).
	struct PendingTemplate
	{
		const ThingTemplate *tt;
		int depth;
		bool includeIdleAnim;
	};
	std::vector<PendingTemplate> pending;
	{
		const std::string mapKey = "maps\\" + m_start->mapName + "\\" + m_start->mapName + ".map";
		std::vector<uint8_t> mapBytes;
		std::string mapErr;
		if (fs->readFile(mapKey, mapBytes, &mapErr) && !mapBytes.empty())
		{
			LoadedMap map;
			MapReadOptions mopts;
			mopts.strict = false;
			mopts.bfme1 = flatLayout;
			if (MapReader::load(mapBytes, mapKey, mopts, map, &mapErr))
			{
				TerrainTypeIndex ttypes;
				std::string terrErr;
				if (TerrainTypes::load(*fs, ttypes, &terrErr))
				{
					for (const TXTextureClass &c : map.heightMap.m_textureClasses)
					{
						if (const std::string *tex = ttypes.findTexture(c.name))
						{
							addVirtualFile(TerrainTypeIndex::textureArchivePath(*tex), false);
							const std::string nrm = TerrainTypeIndex::normalMapName(*tex);
							if (!nrm.empty())
							{
								addVirtualFile(TerrainTypeIndex::textureArchivePath(nrm), false);
							}
						}
					}
				}
				RoadTypeIndex roadTypes;
				const bool haveRoads = TerrainRoads::load(*fs, roadTypes, &terrErr);
				for (const MapObject &obj : map.chunks.objects)
				{
					if (const RoadType *road = haveRoads ? roadTypes.find(obj.m_objectName) : nullptr)
					{
						addTextureName(road->texture);
						addTextureName(RoadShading::normalTextureName(road->texture));
						addW3dName(road->bridgeModelName);
						continue;
					}
					if (const ThingTemplate *tt = m_world->things().findTemplate(obj.m_objectName))
					{
						pending.push_back({ tt, 0, false });
					}
				}
				// the water, the rivers, the waves and the terrain's overlay textures (GodotMapTerrain reads them while the match loads)
				for (const StandingWaterArea &a : map.chunks.standingWaterAreas)
				{
					std::string stem = a.fxShader;
					if (stem.size() > 4 && AsciiStringUtil::compareNoCase(stem.substr(stem.size() - 4), ".w3d") == 0) stem.resize(stem.size() - 4);
					addW3dName(stem); // its material's textures come with the texture scan
					addTextureName(a.bumpMapTexture);
					addTextureName(a.skyTexture);
				}
				for (const StandingWaveArea &a : map.chunks.standingWaveAreas) addTextureName(a.texture);
				for (const RiverArea &r : map.chunks.riverAreas)
				{
					for (const std::string *t : { &r.riverTexture, &r.sparkleTexture, &r.noiseTexture, &r.alphaEdgeTexture }) addTextureName(*t);
				}
				if (map.chunks.hasEnvironmentData)
				{
					addTextureName(map.chunks.environment.cloudTexture);
					addTextureName(map.chunks.environment.macroTexture);
				}
				for (const SidesInfo &side : map.sides.sides)
				{
					for (const BuildListInfo &entry : side.buildList)
					{
						if (const ThingTemplate *tt = m_world->things().findTemplate(entry.templateName))
						{
							pending.push_back({ tt, 0, false });
						}
					}
				}
				for (const FactionBuildList &bl : map.sides.factionBuildLists)
				{
					for (const BuildListInfo &entry : bl.entries)
					{
						if (const ThingTemplate *tt = m_world->things().findTemplate(entry.templateName))
						{
							pending.push_back({ tt, 0, false });
						}
					}
				}
			}
		}
	}

	// 2. Collect every resolved player faction's starting fortress/units (+ depth-1 buildables)
	std::vector<std::string> factionLabels;
	std::set<std::string> seenSides;
	for (const SkirmishGameSlot &slot : m_start->message.game.slots)
	{
		if (slot.state < SLOT_EASY_AI || slot.state > SLOT_PLAYER || slot.playerTemplate < 0)
		{
			continue;
		}
		const PlayerTemplate *pt = m_world->playerTemplates().getNthPlayerTemplate(slot.playerTemplate);
		if (!pt) continue;
		if (!pt->m_side.empty() && seenSides.insert(pt->m_side).second)
		{
			factionLabels.push_back(pt->m_side);
		}
		if (!pt->m_startingBuilding.empty())
		{
			if (const ThingTemplate *tt = m_world->things().findTemplate(pt->m_startingBuilding))
			{
				pending.push_back({ tt, 0, true });
			}
		}
		for (const std::string &u : pt->m_startingUnit)
		{
			if (!u.empty())
			{
				if (const ThingTemplate *tt = m_world->things().findTemplate(u))
				{
					pending.push_back({ tt, 0, true });
				}
			}
		}
		if (!pt->m_beaconName.empty())
		{
			if (const ThingTemplate *tt = m_world->things().findTemplate(pt->m_beaconName))
			{
				pending.push_back({ tt, 0, false });
			}
		}
	}

	if (full)
	{
		for (const SkirmishGameSlot &slot : m_start->message.game.slots)
		{
			if (slot.state < SLOT_EASY_AI || slot.state > SLOT_PLAYER || slot.playerTemplate < 0) continue;
			const PlayerTemplate *pt = m_world->playerTemplates().getNthPlayerTemplate(slot.playerTemplate);
			if (!pt) continue;
			for (const std::string &hero : pt->m_buildableHeroesMP)
			{
				if (const ThingTemplate *tt = m_world->things().findTemplate(hero)) pending.push_back({ tt, 1, false });
			}
		}
	}

	// The pictures of the buttons a template's command set shows, and (in the background) every particle texture: small files, first in line
	if (m_webImageTextures.empty())
	{
		m_webImageTextures = mappedImageTextures(*fs);
	}
	auto addButtonImages = [&](const CommandButton &button) {
		const int keep = tier;
		tier = 0;
		for (const std::string &image : button.m_buttonImageName)
		{
			const auto it = m_webImageTextures.find(AsciiStringUtil::lowered(image));
			if (it != m_webImageTextures.end()) addTextureName(it->second);
		}
		tier = keep;
	};
	if (full && m_fxPlayer)
	{
		for (const std::string &name : m_fxPlayer->templateTextures())
		{
			const ParticleTextureResolution res = ResolveParticleTexture(name, [&](const std::string &p) { return fs->doesFileExist(p); });
			if (res.Found) addVirtualFile(res.Path, false);
		}
	}

	// Common match indicators (move hint / rally / build plot markers)
	for (const char *commonName : { "SCMoveHint", "MPBeacon", "RallyPointMarker" })
	{
		if (const ThingTemplate *tt = m_world->things().findTemplate(commonName))
		{
			pending.push_back({ tt, 0, false });
		}
	}

	ModelConditionFlags lateConditions; // body damage and weather variants: not on screen when a match starts
	for (const char *bit : { "DAMAGED", "REALLYDAMAGED", "RUBBLE", "SNOW", "POST_RUBBLE", "POST_COLLAPSE", "COLLAPSING" })
	{
		const int index = CombatNames::modelCondition(bit);
		if (index >= 0) lateConditions.set(index);
	}
	const int maxDepth = full ? 4 : 1;
	auto addAnimations = [&](const AnimationStateInfo &as) {
		for (const W3DAnimationInfo &anim : as.animations)
		{
			// HIERARCHY.CLIP: the clip's file and its skeleton's file
			const std::string &clip = anim.clipName();
			const size_t dot = clip.find('.');
			addW3dName(dot == std::string::npos ? clip : clip.substr(dot + 1));
			if (dot != std::string::npos) addW3dName(clip.substr(0, dot));
		}
	};
	CastleTemplateStore castleLayouts;
	castleLayouts.setLoader(CastleTemplateStore::fileSystemLoader(*fs));
	std::set<std::string> seenTemplates;
	// breadth first: a template is expanded at the smallest depth it is reached with
	for (size_t next = 0; next < pending.size(); ++next)
	{
		const PendingTemplate cur = pending[next];
		const ThingTemplate *tt = cur.tt;
		if (!tt || !seenTemplates.insert(tt->getName()).second)
		{
			continue;
		}
		for (const ThingTemplate::Nugget &n : tt->getFinalOverride()->drawModules().nuggets())
		{
			tier = full ? cur.depth + 1 : 0;
			if (const W3DModelDrawModuleData *draw = dynamic_cast<const W3DModelDrawModuleData *>(n.data.get()))
			{
				// Many buildings (every fortress) have a DefaultModelConditionState with the model None and name their real model in a later state,
				// so the states after the default one count too when the default shows nothing.
				bool haveModel = false;
				for (const ModelConditionInfo &state : draw->m_conditionStates)
				{
					const bool late = state.conditions.anyIntersectionWith(lateConditions);
					if (!full && (haveModel || late))
					{
						continue;
					}
					tier = full ? cur.depth + 1 + (late ? maxDepth + 1 : 0) : 0;
					for (const std::string &mn : state.modelNames)
					{
						addW3dName(mn);
						// a map object or a starting object shows its default state; a None state shows nothing, so look further
						if (!state.conditions.any() && !mn.empty() && AsciiStringUtil::compareNoCase(mn, "None") != 0)
						{
							haveModel = true;
						}
					}
					if (!state.skeleton.empty() && AsciiStringUtil::compareNoCase(state.skeleton, "None") != 0)
					{
						addVirtualFile(W3D_Asset_Path(state.skeleton, flatLayout), false);
					}
					for (const TextureSwap &ts : state.textures)
					{
						addTextureName(ts.first);
						addTextureName(ts.second);
					}
				}
				if (full)
				{
					for (const AnimationStateInfo &as : draw->m_animationStates)
					{
						tier = cur.depth + (as.conditions.anyIntersectionWith(lateConditions) ? maxDepth + 1 : 0);
						addAnimations(as);
					}
				}
				else if (cur.depth == 0)
				{
					// what stands on the map plays its idle state from the first frame
					if (const AnimationStateInfo *as = draw->findBestAnimationState(ModelConditionFlags())) addAnimations(*as);
				}
				for (const W3DRandomTextureInfo &rt : draw->m_randomTextures)
				{
					for (const auto &entry : rt.entries) addTextureName(entry.replacement);
				}
				for (const W3DAttachModelInfo &am : draw->m_attachModels)
				{
					for (const auto &model : am.models) addW3dName(model.first);
				}
			}
			else if (const W3DTreeDrawModuleData *tree = dynamic_cast<const W3DTreeDrawModuleData *>(n.data.get()))
			{
				addW3dName(tree->m_modelName);
				addTextureName(tree->m_textureName);
			}
			else if (const W3DPropDrawModuleData *prop = dynamic_cast<const W3DPropDrawModuleData *>(n.data.get()))
			{
				addW3dName(prop->m_modelName); // a floor (W3DFloorDraw, the ground plates of buildings) is a prop draw too
				if (const W3DFloorDrawModuleData *floor = dynamic_cast<const W3DFloorDrawModuleData *>(prop))
				{
					for (const auto &wt : floor->m_weatherTextures)
					{
						if (full || wt.first == 0) addTextureName(wt.second);
					}
				}
			}
		}
		for (const ThingTemplate::Nugget &n : tt->getFinalOverride()->behaviorModules().nuggets())
		{
			if (const HordeContainModuleData *horde = dynamic_cast<const HordeContainModuleData *>(n.data.get()))
			{
				for (const InitialPayloadEntry &entry : horde->m_transport.m_initialPayload)
				{
					if (const ThingTemplate *member = m_world->things().findTemplate(entry.name))
					{
						pending.push_back({ member, cur.depth, cur.includeIdleAnim });
					}
				}
			}
			else if (const CastleBehaviorModuleData *castle = cur.depth == 0 ? dynamic_cast<const CastleBehaviorModuleData *>(n.data.get()) : nullptr)
			{
				// a starting castle unpacks its faction's base layout (foundations, pads, banners) while the match loads
				for (const std::string &side : seenSides)
				{
					const CastleFactionEntry *entry = castle->entryFor(side);
					if (!entry || entry->base.empty()) continue;
					const std::string base = AsciiStringUtil::lowered(entry->base);
					const std::string bse = "Bases\\" + base + "\\" + base + ".bse";
					addVirtualFile(bse, false);
					ArchivedFileInfo info;
					// read here only when it is local: the game must not wait for a download now
					if (!fs->locateFile(bse, info) || !WebFileBridge::rangeReady(info.m_archiveFilename, info.m_offset, info.m_size, false)) continue;
					if (const CastleTemplate *layout = castleLayouts.find(entry->base, nullptr))
					{
						for (const CastleTemplateEntry &e : layout->entries)
						{
							if (const ThingTemplate *piece = m_world->things().findTemplate(e.templateName)) pending.push_back({ piece, 1, false });
						}
					}
				}
			}
			else if (const SpawnBehaviorModuleData *spawner = dynamic_cast<const SpawnBehaviorModuleData *>(n.data.get()))
			{
				// a lair on the map sends its creatures out in the first second of the match
				for (const std::string &name : spawner->m_spawnTemplateNames)
				{
					if (const ThingTemplate *spawned = m_world->things().findTemplate(name))
					{
						pending.push_back({ spawned, cur.depth, cur.includeIdleAnim });
					}
				}
			}
		}
		if (cur.depth <= maxDepth)
		{
			if (const FieldValue *v = tt->findField("CommandSet"))
			{
				if (const std::string *csName = std::get_if<std::string>(v))
				{
					if (const CommandSet *set = m_world->commands().findCommandSet(*csName))
					{
						for (int i = 0; i < CommandSet::slotCapacity(); ++i)
						{
							if (const CommandButton *button = set->getCommandButton(i))
							{
								if (full || cur.depth == 0) addButtonImages(*button);
								const ThingTemplate *built = cur.depth < maxDepth ? button->getThingTemplate() : nullptr;
								if (built)
								{
									pending.push_back({ built, cur.depth + 1, false });
								}
							}
						}
					}
				}
			}
		}
	}

	std::sort(located.begin(), located.end(), [](const LocatedRange &a, const LocatedRange &b) {
		if (a.tier != b.tier) return a.tier < b.tier;
		if (a.archive != b.archive) return a.archive < b.archive;
		return a.offset < b.offset;
	});
	for (const LocatedRange &lr : located)
	{
		Array item;
		item.push_back(toGodot(lr.archive));
		item.push_back((int64_t)lr.offset);
		item.push_back((int64_t)lr.size);
		item.push_back((int64_t)lr.tier);
		ranges.push_back(item);
	}
	std::string label;
	for (size_t i = 0; i < factionLabels.size(); ++i)
	{
		if (i > 0) label += " vs ";
		label += factionLabels[i];
	}
	out["label"] = toGodot(label);
	out["ranges"] = ranges;
	out["w3d_count"] = (int64_t)m_matchPrefetchW3ds.size();
	return out;
}

Dictionary GameWorld::begin_match_texture_prefetch_scan()
{
	Dictionary out;
	out["pending"] = false;
	out["ranges"] = Array();
	m_matchTexScan.reset();
	if (!WebFileBridge::isRemoteStreaming() || m_fs.is_null() || m_matchPrefetchW3ds.empty())
	{
		m_matchPrefetchW3ds.clear();
		return out;
	}
	ArchiveFileSystem *fs = m_fs->archive_fs();
	if (!fs)
	{
		m_matchPrefetchW3ds.clear();
		return out;
	}
	auto scan = std::make_unique<MatchTextureScan>();
	scan->w3dPaths = std::move(m_matchPrefetchW3ds);
	m_matchPrefetchW3ds.clear();
	scan->flatLayout = isBfme1Data(*fs);
	m_matchTexScan = std::move(scan);
	out["pending"] = true;
	out["total"] = (int64_t)m_matchTexScan->w3dPaths.size();
	return out;
}

Dictionary GameWorld::step_match_texture_prefetch_scan(int max_ms)
{
	Dictionary out;
	Array ranges;
	out["ranges"] = ranges;
	out["pending"] = false;
	if (!m_matchTexScan || m_fs.is_null())
	{
		m_matchTexScan.reset();
		return out;
	}
	ArchiveFileSystem *fs = m_fs->archive_fs();
	if (!fs)
	{
		m_matchTexScan.reset();
		return out;
	}
	MatchTextureScan &scan = *m_matchTexScan;
	const double budgetMs = max_ms > 0 ? (double)max_ms : 25.0;
	const double t0 = nowMs();
	std::string err;
	while (scan.nextIdx < scan.w3dPaths.size())
	{
		scan.buf.clear();
		ArchivedFileInfo info;
		// a model whose download failed or did not fit is left out: reading it here would stop the game for the download
		const bool local = fs->locateFile(scan.w3dPaths[scan.nextIdx], info) && WebFileBridge::rangeReady(info.m_archiveFilename, info.m_offset, info.m_size, false);
		if (local && fs->readFile(scan.w3dPaths[scan.nextIdx], scan.buf, &err) && !scan.buf.empty())
		{
			scanW3dChunksForAssets(scan.buf.data(), scan.buf.size(), scan.texNames, scan.hierarchies);
		}
		++scan.nextIdx;
		if ((nowMs() - t0) >= budgetMs)
		{
			break;
		}
	}
	if (scan.nextIdx < scan.w3dPaths.size())
	{
		out["pending"] = true;
		out["done"] = (int64_t)scan.nextIdx;
		out["total"] = (int64_t)scan.w3dPaths.size();
		return out;
	}

	std::set<std::string> seenVirtualPaths;
	struct LocatedRange
	{
		std::string archive;
		uint32_t offset;
		uint32_t size;
	};
	std::vector<LocatedRange> located;
	auto addVirtualFile = [&](const std::string &vpath) {
		if (vpath.empty()) return;
		const std::string low = AsciiStringUtil::lowered(vpath);
		if (!seenVirtualPaths.insert(low).second) return;
		ArchivedFileInfo info;
		if (!fs->locateFile(vpath, info) || info.m_size == 0) return;
		const std::string rel = relativeWebArchivePath(info.m_archiveFilename);
		if (rel.empty()) return;
		located.push_back({ rel, info.m_offset, info.m_size });
	};
	for (const std::string &h : scan.hierarchies)
	{
		if (!h.empty() && AsciiStringUtil::compareNoCase(h, "None") != 0)
		{
			addVirtualFile(W3D_Asset_Path(h, scan.flatLayout));
		}
	}
	// the house colour textures of what the models use (housecolor.ini)
	std::vector<uint8_t> hcBytes;
	HouseColorTable houseColors;
	if (fs->readFile("data\\ini\\housecolor.ini", hcBytes, &err) && houseColors.Parse(std::string(hcBytes.begin(), hcBytes.end()), &err))
	{
		std::vector<std::string> houseTextures;
		for (const std::string &tn : scan.texNames)
		{
			if (const std::string *hc = houseColors.Find(tn)) houseTextures.push_back(*hc);
		}
		scan.texNames.insert(houseTextures.begin(), houseTextures.end());
	}
	for (const std::string &tn : scan.texNames)
	{
		const TextureResolution res = Resolve_Packed_W3D_Texture(tn, [&](const std::string &p) { return fs->doesFileExist(p); }, scan.flatLayout);
		for (const std::string &p : res.Tried)
		{
			if (fs->doesFileExist(p))
			{
				addVirtualFile(p);
				break;
			}
		}
		if (tn.size() > 4) addVirtualFile("art\\textures\\" + tn.substr(0, tn.size() - 3) + "basis"); // a PCA water texture's basis (GodotMapTerrain)
	}
	std::sort(located.begin(), located.end(), [](const LocatedRange &a, const LocatedRange &b) {
		if (a.archive != b.archive) return a.archive < b.archive;
		return a.offset < b.offset;
	});
	for (const LocatedRange &lr : located)
	{
		Array item;
		item.push_back(toGodot(lr.archive));
		item.push_back((int64_t)lr.offset);
		item.push_back((int64_t)lr.size);
		ranges.push_back(item);
	}
	out["ranges"] = ranges;
	out["texture_count"] = (int64_t)scan.texNames.size();
	out["pending"] = false;
	m_matchTexScan.reset();
	return out;
}

Dictionary GameWorld::collect_match_texture_prefetch_spec()
{
	Dictionary st = begin_match_texture_prefetch_scan();
	while (st.get("pending", false))
	{
		st = step_match_texture_prefetch_scan(100000);
	}
	return st;
}

// S-029 (1): no pivot-fade dither for the first two seconds of a game (the black dither pixels are conspicuous on snowy maps).
void GameWorld::begin_fade_warmup()
{
	W3D_Set_Fade_Warmup(2000); // the instancer reads Godot's engine clock for both ends of the warm-up
}

void GameWorld::prewarm_match_models(W3DInstancer &dyn, Dictionary &timings)
{
	// Lane PERF-4 (owner report 2026-11-10: the first Uruk / the first build flag stutters). The models are built exactly as the live
	// drawables ask for them (the same instancer, house colours already enabled) and kept under their plain, lower-cased key in
	// `m_dynamicModels` with no instance: nothing draws, and the first drawable that needs one reuses it instead of paying the W3D,
	// texture and material build at the moment the unit appears or the building is placed.
	const double t0 = nowMs();
	timings["model_preload_ms"] = 0.0;
	if (std::getenv("OPENBFME_NO_MODEL_PRELOAD") != nullptr)
	{
		return; // A/B and profile runs can keep the old first-use cost
	}
	const DisplayServer *display = DisplayServer::get_singleton();
	if (display && display->get_name() == String("headless"))
	{
		return; // a headless game draws nothing: building its models would only slow the run down
	}
	if (!m_game || !m_world)
	{
		return;
	}
	const auto worldContext = m_world->enterContext(); // commands() / the templates read this world's stores
	// The live draw path asks for a coloured model when m_houseColors is on and the owner colour is nonzero (Render_House_Color_Params
	// kind 1). Prewarm the distinct player colours too; the local player's colour goes first so its initial pass and first waves cover
	// the units the player sees and builds first.
	std::vector<HouseColorParams> colors;
	HouseColorParams localColor;
	if (m_houseColors)
	{
		auto addColor = [&](const HouseColorParams &p) {
			if (p.kind <= 0)
			{
				return;
			}
			for (const HouseColorParams &q : colors)
			{
				if (q.kind == p.kind && q.colors[0] == p.colors[0] && q.colors[1] == p.colors[1] && q.colors[2] == p.colors[2])
				{
					return;
				}
			}
			colors.push_back(p);
		};
		if (const ::Player *local = m_game->players().getLocalPlayer())
		{
			localColor = Render_House_Color_Params(local->getPlayerColor(), 0, nullptr);
			addColor(localColor);
		}
		for (int i = 0; i < m_game->players().getPlayerCount(); ++i)
		{
			const ::Player *player = m_game->players().getNthPlayer(i);
			if (player && !player->isObserver())
			{
				addColor(Render_House_Color_Params(player->getPlayerColor(), 0, nullptr));
			}
		}
	}
	std::set<std::string> seenTemplates;
	std::set<std::string> models; // lower-cased W3D names, the m_dynamicModels key
	std::set<std::string> remainingSeen; // the other model-condition states, for the time waves
	std::vector<PrewarmJob> remaining;   // in encounter order (the local player's graph first)
	std::vector<std::pair<const ThingTemplate *, bool>> pending; // template, essential (a live object's states load now)
	auto addModel = [&](const std::string &name) {
		if (!name.empty() && AsciiStringUtil::compareNoCase(name, "None") != 0)
		{
			models.insert(AsciiStringUtil::lowered(name));
		}
	};
	auto loadsEarly = [](const ModelConditionInfo &state) {
		// A building's first rubble/death look and its construction look are paid at the moment they first appear; a
		// time wave may not have reached them. Load them with the main pass (owner report 2026-11-11: the first
		// destruction of a building type stuttered).
		static const int rubble = ModelCondition::indexOf("RUBBLE");
		static const int die = ModelCondition::indexOf("DIE");
		static const int death = ModelCondition::indexOf("DEATH");
		static const int postCollapse = ModelCondition::indexOf("POST_COLLAPSE");
		static const int constructing = ModelCondition::indexOf("ACTIVELY_BEING_CONSTRUCTED");
		return (rubble >= 0 && state.conditions.test(rubble)) || (die >= 0 && state.conditions.test(die)) || (death >= 0 && state.conditions.test(death))
			|| (postCollapse >= 0 && state.conditions.test(postCollapse)) || (constructing >= 0 && state.conditions.test(constructing));
	};
	auto addRemaining = [&](const std::string &name, const std::vector<TextureSwap> &swaps) {
		if (!name.empty() && AsciiStringUtil::compareNoCase(name, "None") != 0)
		{
			const std::string model = AsciiStringUtil::lowered(name);
			auto push = [&](const HouseColorParams &color) {
				const PrewarmJob job{ model, swaps, color };
				if (remainingSeen.insert(prewarmJobKey(job.model, job.swaps, job.color)).second)
				{
					remaining.push_back(job);
				}
			};
			if (localColor.kind > 0)
			{
				push(localColor); // the local player's units / buildings first
			}
			push(HouseColorParams{}); // unowned / no-colour users keep the plain model
			for (const HouseColorParams &color : colors)
			{
				if (color.kind != localColor.kind || color.colors[0] != localColor.colors[0] || color.colors[1] != localColor.colors[1] ||
					color.colors[2] != localColor.colors[2])
				{
					push(color);
				}
			}
		}
	};
	std::function<void(const ThingTemplate *, bool)> addTemplate = [&](const ThingTemplate *tt, bool essential) {
		if (!tt || !seenTemplates.insert(tt->getName()).second)
		{
			return;
		}
		addModel(toNative(get_template_model(toGodot(tt->getName()))));
		// every other model-condition state of the same template (upgrades, rubble, damage, ...), queued for a later wave
		for (const ThingTemplate::Nugget &n : tt->getFinalOverride()->drawModules().nuggets())
		{
			if (const W3DModelDrawModuleData *draw = dynamic_cast<const W3DModelDrawModuleData *>(n.data.get()))
			{
				for (const ModelConditionInfo &state : draw->m_conditionStates)
				{
					for (const std::string &name : state.modelNames)
					{
						if (essential || loadsEarly(state))
						{
							addModel(name); // a live object's states, or a building's destruction / construction look: load them now
						}
						else
						{
							addRemaining(name, {}); // a production / upgrade state: a later wave
						}
						if (!state.textures.empty())
						{
							addRemaining(name, state.textures); // its `Texture = A B` variant (an upgrade / snow look)
						}
					}
				}
			}
		}
		// a horde's default model is only its marker; the visible soldiers are its HordeContain payload members
		for (const ThingTemplate::Nugget &n : tt->getFinalOverride()->behaviorModules().nuggets())
		{
			if (const HordeContainModuleData *horde = dynamic_cast<const HordeContainModuleData *>(n.data.get()))
			{
				for (const InitialPayloadEntry &entry : horde->m_transport.m_initialPayload)
				{
					if (const ThingTemplate *member = m_world->things().findTemplate(entry.name))
					{
						pending.push_back({ member, essential });
					}
				}
				// owner report 2026-11-13: the banner carrier is spawned at runtime (BannerCarriersAllowed), so its model was built on the first
				// appearance and the carrier took seconds to show. Preload the banner template with its horde.
				for (const std::string &bannerName : horde->m_bannerCarriersAllowed)
				{
					if (const ThingTemplate *banner = m_world->things().findTemplate(bannerName))
					{
						pending.push_back({ banner, essential });
					}
				}
			}
		}
		// The placement cursor is NOT added here: PlacementGhostRenderer owns a separate per-icon W3DInstancer and does not read
		// m_dynamicModels, so a copy built in this instancer would never be reused by the ghost.
		std::string commandSet;
		if (const FieldValue *v = tt->findField("CommandSet"))
		{
			if (const std::string *name = std::get_if<std::string>(v))
			{
				commandSet = *name;
			}
		}
		if (!commandSet.empty())
		{
			if (const CommandSet *set = m_world->commands().findCommandSet(commandSet))
			{
				for (int i = 0; i < CommandSet::slotCapacity(); ++i)
				{
					if (const CommandButton *button = set->getCommandButton(i))
					{
						if (const ThingTemplate *built = button->getThingTemplate())
						{
							pending.push_back({ built, false });
						}
					}
				}
			}
		}
	};
	// The match's live objects seed the graph: every player's starting fortress / units (local and enemies) and the map's
	// neutral creatures and lairs. Their CommandSets then give every buildable unit / building of those factions; the model
	// set is deduplicated, so factions that share troops pay for them once. The local player's graph goes first, so its
	// remaining states are the first waves.
	const ::Player *localPlayer = m_game->players().getLocalPlayer();
	for (const ::Object *o = m_game->logic().getFirstObject(); o; o = o->getNextObject())
	{
		if (!localPlayer || o->getControllingPlayer() != localPlayer)
		{
			pending.push_back({ o->getTemplate(), true });
		}
	}
	for (int i = 0; i < m_game->players().getPlayerCount(); ++i)
	{
		const ::Player *player = m_game->players().getNthPlayer(i);
		if (!player || player->isObserver())
		{
			continue;
		}
		if (const PlayerTemplate *playerTemplate = player->getPlayerTemplate())
		{
			for (const std::string &name : playerTemplate->m_buildableHeroesMP)
			{
				if (const ThingTemplate *tt = m_world->things().findTemplate(name))
				{
					pending.push_back({ tt, false });
				}
			}
		}
	}
	// The map's own objects and build lists: the neutral creatures, lairs and camp flags are not live objects at load time, so
	// a map script that reveals one would otherwise build its model (the CAPFLAG_SKN family has every faction's flag) during play.
	const LoadedMap &map = m_game->map();
	for (const MapObject &object : map.chunks.objects)
	{
		if (const ThingTemplate *tt = m_world->things().findTemplate(object.m_objectName))
		{
			pending.push_back({ tt, false });
		}
	}
	for (const SidesInfo &side : map.sides.sides)
	{
		for (const BuildListInfo &entry : side.buildList)
		{
			if (const ThingTemplate *tt = m_world->things().findTemplate(entry.templateName))
			{
				pending.push_back({ tt, false });
			}
		}
	}
	for (const FactionBuildList &buildList : map.sides.factionBuildLists)
	{
		for (const BuildListInfo &entry : buildList.entries)
		{
			if (const ThingTemplate *tt = m_world->things().findTemplate(entry.templateName))
			{
				pending.push_back({ tt, false });
			}
		}
	}
	// Pushed last, so the local player's graph is visited first by the LIFO walk: its remaining states lead the waves.
	if (localPlayer)
	{
		for (const ::Object *o = m_game->logic().getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() == localPlayer)
			{
				pending.push_back({ o->getTemplate(), true });
			}
		}
	}
	while (!pending.empty())
	{
		const std::pair<const ThingTemplate *, bool> entry = pending.back();
		pending.pop_back();
		addTemplate(entry.first, entry.second);
	}
	// The initial models above were built plain; every player colour also needs its live key for the first spawn / first state.
	// The local colour is built in the load pass below; the other players' colours are queued, and the wave loop does not cap
	// coloured jobs below.
	for (const std::string &model : models)
	{
		for (const HouseColorParams &color : colors)
		{
			const PrewarmJob job{ model, {}, color };
			if (remainingSeen.insert(prewarmJobKey(job.model, job.swaps, job.color)).second)
			{
				remaining.push_back(job);
			}
		}
	}
	CameraSettings camera;
	std::string cameraError;
	if (m_fs.is_valid() && m_fs->archive_fs() && CameraSettings::load(*m_fs->archive_fs(), camera, &cameraError))
	{
		addModel(camera.moveHintName); // the in-game UI's move hint (retail SCMoveHint)
	}
	else if (m_fs.is_valid() && m_fs->archive_fs())
	{
		const String error = cameraError.empty() ? String("CameraSettings::load failed") : toGodot(cameraError);
		timings["camera_error"] = error;
		UtilityFunctions::push_warning("GAME model preload camera settings: ", error);
	}
	for (const std::string &model : models)
	{
		if (m_dynamicModels.count(model))
		{
			continue;
		}
		const int64_t id = dyn.add_model(toGodot(model));
		if (id < 0)
		{
			continue; // the instancer's report names why; a missing optional model must not fail the load
		}
		m_dynamicModels[model] = id;
	}
	// The local player's colour is what the first played frames show: build those variants in the load pass, while the other players'
	// colours wait for the waves (their units are usually farther away and appear later).
	if (localColor.kind > 0)
	{
		PackedInt64Array palette;
		for (int i = 0; i < 3; ++i)
		{
			palette.push_back((int64_t)localColor.colors[i]);
		}
		for (const std::string &model : models)
		{
			const std::string animated = animatedColoredKey(model, {}, localColor);
			const std::string stationary = staticColoredKey(model, {}, localColor);
			if (m_dynamicModels.count(animated) || m_dynamicModels.count(stationary))
			{
				continue;
			}
			const int64_t id = dyn.add_model_colored(toGodot(model), localColor.kind, palette);
			if (id >= 0)
			{
				m_dynamicModels[animated] = id;
				m_dynamicModels[stationary] = id;
			}
		}
	}
	// The rest of the present factions' / map's model-condition states go to the time waves, one spare-time model each.
	m_prewarmQueue.clear();
	m_prewarmCursor = 0;
	m_prewarmBuilt = m_prewarmFailed = 0;
	// a few minutes of waves; OPENBFME_PREWARM_WAVES_MAX tunes it (0: every remaining model)
	const size_t waveLimit = prewarm::waveLimit(std::getenv("OPENBFME_PREWARM_WAVES_MAX"), remaining.size());
	for (const PrewarmJob &job : remaining)
	{
		// Coloured variants are the ordinary player-owned units / buildings; warm every one of them, not just the first
		// waveLimit plain states. A limit on those would leave the other players' models for the first live spawn.
		if (job.color.kind <= 0 && m_prewarmQueue.size() >= waveLimit)
		{
			break;
		}
		if (!m_dynamicModels.count(prewarmJobKey(job.model, job.swaps, job.color)))
		{
			m_prewarmQueue.push_back(job);
		}
	}
	m_prewarmNextMs = nowMs() + 2500.0; // let the first game frames (shaders, terrain, HUD) settle
	if (!m_prewarmQueue.empty())
	{
		UtilityFunctions::print("GAME model preload waves: ", (int64_t)m_prewarmQueue.size(), " models queued after the load (", (int64_t)remaining.size(),
			" states found)");
	}
	timings["model_preload_ms"] = timing::elapsedMs(t0);
}

void GameWorld::prewarm_wave_tick()
{
	if (m_prewarmCursor >= m_prewarmQueue.size() || !m_game || m_dynamicId == 0)
	{
		return;
	}
	if (std::getenv("OPENBFME_NO_MODEL_PRELOAD") != nullptr)
	{
		return;
	}
	const DisplayServer *display = DisplayServer::get_singleton();
	if (display && display->get_name() == String("headless"))
	{
		return;
	}
	const double now = nowMs();
	if (now < m_prewarmNextMs)
	{
		return;
	}
	// One wave per spell of spare main-thread time: a busy frame (a battle, the HUD, a load transition) defers the wave.
	if (!m_paused && m_lastMainCpuMs > 8.0)
	{
		m_prewarmNextMs = now + 500.0;
		return;
	}
	W3DInstancer *dyn = instancerOf(m_dynamicId);
	if (!dyn)
	{
		return;
	}
	const PrewarmJob job = m_prewarmQueue[m_prewarmCursor++];
	if (m_dynamicModels.count(prewarmJobKey(job.model, job.swaps, job.color)))
	{
		m_prewarmNextMs = now + 100.0;
		return;
	}
	if (!job.swaps.empty())
	{
		dyn->Set_Build_Texture_Swaps(job.swaps); // taken by the add below (stop S-5015)
	}
	const double t0 = nowMs();
	int64_t id = -1;
	if (job.color.kind > 0)
	{
		PackedInt64Array palette;
		for (int i = 0; i < 3; ++i)
		{
			palette.push_back((int64_t)job.color.colors[i]);
		}
		id = dyn->add_model_colored(toGodot(job.model), job.color.kind, palette);
	}
	else
	{
		id = dyn->add_model(toGodot(job.model));
	}
	const double builtMs = timing::elapsedMs(t0);
	if (id >= 0)
	{
		if (job.color.kind > 0)
		{
			m_dynamicModels[animatedColoredKey(job.model, job.swaps, job.color)] = id;
			m_dynamicModels[staticColoredKey(job.model, job.swaps, job.color)] = id;
		}
		else
		{
			m_dynamicModels[job.model + W3DInstancer::Texture_Swap_Suffix(job.swaps)] = id;
		}
		++m_prewarmBuilt;
	}
	else
	{
		++m_prewarmFailed;
	}
	// A 10 ms model waits 2 s; a 100 ms one waits 5.5 s. Paused frames can afford a shorter gap (no game frame is disturbed).
	const double minDelay = m_paused ? 250.0 : 2000.0;
	m_prewarmNextMs = now + std::min(15000.0, std::max(minDelay, 500.0 + builtMs * 50.0));
	UtilityFunctions::print("GAME model preload wave: ", toGodot(job.model), " (", builtMs, " ms), ", m_prewarmBuilt, " built, ",
		(int64_t)(m_prewarmQueue.size() - m_prewarmCursor), " left");
	if (m_prewarmCursor >= m_prewarmQueue.size())
	{
		UtilityFunctions::print("GAME model preload waves complete: ", m_prewarmBuilt, " built, ", m_prewarmFailed, " failed");
	}
}

} // namespace godot
