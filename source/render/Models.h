// Detailed procedural models (cars, wheels, people, street furniture).
#pragma once
#include "Mesh.h"

void buildCarModel(MeshData* m, int model);
void buildTowBed(MeshData* m);   // the tow truck's tilting flatbed (model space of the truck)
void buildAlloyWheel(MeshData* m);
void buildSteelWheel(MeshData* m);
void buildPeople(MeshLibrary& lib);
void buildPs1Part(MeshBuilder& b, int part);   // PS1-style people (Vita edition)
void buildRoom(MeshBuilder& b, const World& w, int interiorIndex);
void buildShopDoor(MeshData* m);
void buildShopDoorGlass(MeshData* m);
void buildCellDoor(MeshData* m);
void buildRankMark(MeshData* m);
void buildSupportUnits(MeshLibrary& lib);      // police dog parts, the Air 3 helicopter, its searchlight
// Lettering from the HUD font as geometry: origin = bottom-left, along = reading direction (unit).
float signTextWidth(const char* text, float height);
void signText(MeshBuilder& b, Vec3 origin, Vec3 along, float height, const char* text);

// Street furniture, placed into city chunks.
void buildTrafficSignal(MeshBuilder& b, const Vec2& corner, int facing, bool avenueHeads);
void buildSteamStack(MeshBuilder& b, const Vec2& p);
void buildTrashCan(MeshBuilder& b, const Vec2& p);
void buildNewsBox(MeshBuilder& b, const Vec2& p, float heading, int colorIdx);
void buildMailbox(MeshBuilder& b, const Vec2& p, float heading);
void buildSubwayEntrance(MeshBuilder& b, const Vec2& p, float heading);
void buildStreetTree(MeshBuilder& b, const Vec2& p, float size);
void buildManhole(MeshBuilder& b, const Vec2& p);
