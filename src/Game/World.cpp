/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/

#include <BinF/Game/World.hpp>
#include <BinF/Game/Camera.hpp>
#include <BinF/Game/Assets.hpp>
#include <BinF/Game/WorldGen.hpp>

#include <BinF/Engine.hpp>

#include <type_traits>


namespace BinF::Game {

    /*
        
        About ChunkCache -----
        Generating chunks on the fly is possible currently as we do not 
            need to store any changes, but it isn't optimal. It is 
            expensive, both in allocating resources and the algorithm.
        Thus, to combat that, we store Caches of chunks (chunks of chunks),
            on the disk, and also in memory.
        The biggest difference is that the memory chunk cache shares chunks 
            with its neighbours, so that while transitioning to a new cache
            the game doesn't lag/hang.
        Shared chunks from caches (C = current cache):
            [ 1 2 3 ] -> corners aren't a problem here ^^
            [ 4 C 5 ]
            [ 6 7 8 ] 

        Reading is split into 6 chunk segments (home segments)

    */

    static_assert(std::is_trivially_copyable<ChunkData>::value, "Chunks need be copied!");
    static_assert(std::is_trivially_destructible<ChunkData>::value, "Chunk need be destroyable!");

    // CHUNKY DATA ---------
    constexpr u8 LocalChunkAmount       = 9; /* 3x3, REMEMBER: update RenderWorld when this changes */
    constexpr u8 ChunkCacheIndependent  = 18U;
    constexpr u8 ChunkCacheMargin       = 4U;
    constexpr u8 ChunkCacheShared       = ChunkCacheMargin * 2U;
    constexpr u8 ChunkCacheTotal        = ChunkCacheIndependent + ChunkCacheShared;

    constexpr u16   ChunkCacheArea      = Engine::Sqr<u16>(ChunkCacheTotal);
    constexpr u16   ChunkHomeArea       = Engine::Sqr<u16>(ChunkCacheIndependent);
    constexpr u8    ChunkGenBytes       = (ChunkHomeArea + 7U) / 8U;
    
    constexpr u8    ChunkHomeSegment    = 6U;
    constexpr u8    ChunkSegmentRow     = ChunkCacheIndependent / ChunkHomeSegment + 2U;
    constexpr u8    ChunkSegmentTotal   = ChunkCacheTotal * ChunkSegmentRow;
    constexpr u8    SegmentMaxLength    = Engine::Max(ChunkHomeSegment, ChunkCacheMargin);

    constexpr u8    SegmentsPerUpdate   = 12U;

    constexpr u32   MaxIndexedRegions   = 2048U;

    static_assert(ChunkCacheMargin < ChunkCacheIndependent);
    static_assert(ChunkCacheIndependent % ChunkHomeSegment == 0);

    /* 
        16 bytes of magic energy 
        why? well, 
            first it helps against read wear (instead of reading smaller chunks to check each file), 
            second it is a stable identifier, 
            third, why not?
    */
    constexpr char Magic[] = "HoshimachiSuisei";
    constexpr u32 CacheFileVersion  = 1;
    using ChunkGenCache = u8[ChunkGenBytes];

    struct CacheFileHeader {
        u8 Magic[16];
        u32 Version;
        u32 BytesOfChunk; // sizeof ChunkData
        WorldAxis HomeX, HomeY;
        ChunkGenCache StoredChunks;
    };

    static_assert(sizeof(Magic)-1 == sizeof(CacheFileHeader::Magic), "16-byte magical");
    static_assert(sizeof(CacheFileHeader) == 76, "Unexpected v1 header size");

    constexpr u32 CacheHeaderSize   = sizeof(CacheFileHeader);
    constexpr u32 CacheFileSize     = CacheHeaderSize + ChunkHomeArea * sizeof(ChunkData);

    static_assert(CacheFileSize <= Engine::MaxFileSize, "Cannot support size");

    struct Region {
        s32 x, y;
    };

    constexpr u32 IndexFileSize = sizeof(u32) + MaxIndexedRegions * sizeof(Region);

    static_assert(IndexFileSize <= Engine::MaxFileSize);

    struct CacheSlot {
        // Empty: ready to be filled
        // Loading: being written to by disk
        // Ready: loaded and usuable
        // Flushing: Writing back to disk
        // Error: allocation failure!
        enum class State : u8 { Empty = 0, Loading, Ready, Flushing, Error = 0xFF };
        // Missing: not generated
        // Present: same as in file
        // Dirty: not equal to file (if exists already)
        enum class SegState : u8 { Missing = 0, Present, Dirty };
        
        ChunkData* Chunks = nullptr; // not owned by cache slot (as Chunk Cache lives in PSRAM)
        State state = State::Empty;

        SegState Present[ChunkSegmentTotal];
        ChunkGenCache Gen; // only of the file's

        Region region = { 0, 0 };
        u16 Cursor = 0U; // loader (in segments)

        Engine::FileHandle* cacheFile;
    };


    static bool WorldViewInitialized = false;
    static WorldAxis LastCameraX = 0;
    static WorldAxis LastCameraY = 0;


    static ChunkData WorldView[LocalChunkAmount] = { };
    static bool WorldViewDirty[LocalChunkAmount] = { };
    static CacheSlot CacheSlots[2]; // ~ 2 kb

    // -1 when none is active
    static s32 CurrentSlot = -1;


    static inline s32 RegionOf(WorldAxis chunkCoord) { return Engine::FloorDiv<s32>(chunkCoord, ChunkCacheIndependent); }
    static inline bool SameRegion(const Region& a, const Region& b) {
        return (a.x == b.x) && (a.y == b.y);
    }
    static inline Region OwnerOf(s32 x, s32 y) {
        return { RegionOf(x), RegionOf(y) };
    }
    static inline u16 SegmentOf(u16 indx) {
        const u16 x = indx % ChunkCacheTotal;
        const u16 y = indx / ChunkCacheTotal;

        u16 seg;

        if (x < ChunkCacheMargin)
            seg = 0;
        else if (x >= ChunkCacheMargin + ChunkCacheIndependent)
            seg = ChunkSegmentRow - 1;
        else 
            seg = 1 + (x - ChunkCacheMargin) / ChunkHomeSegment;
        
        return y * ChunkSegmentRow + seg;
    }
    static inline u16 SegmentStart(u16 seg, u8& count) {
        const u16 row = seg / ChunkSegmentRow;
        const u16 col = seg % ChunkSegmentRow;

        if (col == 0) {
            count = ChunkCacheMargin;
            return row * ChunkCacheTotal;
        }
        else if (col == ChunkSegmentRow - 1) {
            count = ChunkCacheMargin;
            return row * ChunkCacheTotal + ChunkCacheMargin + ChunkCacheIndependent;
        }
        else {
            count = ChunkHomeSegment;
            return row * ChunkCacheTotal + ChunkCacheMargin + (col - 1) * ChunkHomeSegment;
        }
    }

    // Bit helpers for GenCache

    static inline bool GetBit(const u8* b, u16 indx) {
        return (b[indx >> 3] >> (indx & 7U)) & 1U;
    }
    static inline void SetBit(u8* b, u16 indx) {
        b[indx >> 3] |= static_cast<u8>(1U << (indx & 7U));
    }
    static inline bool AnyBit(const u8* b, u16 first, u16 count) {
        for (u16 i = 0; i < count; i++)
            if (GetBit(b, first+i)) return true;
        return false;
    }
    static inline void SetBits(u8* b, u16 first, u16 count) {
        for (u16 i = 0; i < count; i++)
            SetBit(b, first+i);
    }
    static inline void ClearBits(u8* b, u16 first, u16 count) {
        for (u16 i = 0; i < count; i++)
            b[(first + i) >> 3] &= (u8)~(1U << ((first + i) & 7U));
    }
    
    static inline bool Active(const CacheSlot& s) {
        return s.Chunks && s.state == CacheSlot::State::Ready /* loading from a loading cache can cause undefined behaviour */;
    }

    // indx within the ChunkCacheTotal² area
    // -1 if outside
    static inline s32 SlotIndex(const CacheSlot& s, s32 x, s32 y) {
        const s32 gx = x - (s.region.x * ChunkCacheIndependent - ChunkCacheMargin);
        const s32 gy = y - (s.region.y * ChunkCacheIndependent - ChunkCacheMargin);

        if (gx < 0 || gy < 0 || gx >= (s32)ChunkCacheTotal || gy >= (s32) ChunkCacheTotal) return -1;

        return gy * (s32)ChunkCacheTotal + gx;
    }

    static inline u16 HomeIndex(s32 x, s32 y) {
        const Region owner = OwnerOf(x, y);

        const u16 hx = x - owner.x * ChunkCacheIndependent;
        const u16 hy = y - owner.y * ChunkCacheIndependent;

        return hy * ChunkCacheIndependent + hx;
    }
    static inline u32 ChunkOffset(u16 indx) {
        return CacheHeaderSize + indx * sizeof(ChunkData);
    }

    static void CachePath(char* out, u32 n, s32 rx, s32 ry) {
        Engine::Snprintf(out, n, "/cache_%ld_%ld%s", (long)rx, (long)ry, Engine::FSExtension);
    }


    // wrapper of GenChunk
    // true if gen worked, otherwise false
    static bool GenerateChunkSafe(s32 x, s32 y, ChunkData& chunk) {
        ChunkData* gend = GenerateChunk(x, y);
        if (gend) {
            chunk = *gend;
            Engine::Free<ChunkData>(gend);
        } else {
            Engine::Memset(&chunk, 0U, sizeof(ChunkData));
            Logger.Warn("(World) GenerateChunk failed!");
        }

        // never trust GenChunk coords
        chunk.x = x;
        chunk.y = y;

        return gend;
    }

    static Engine::FileHandle* OpenIndex(bool create) {
        char path[50];
        Engine::Snprintf(path, sizeof(path), "/world_index%s", Engine::FSExtension);

        if (Engine::FileSystem.FileExists(path)) {
            Engine::FileHandle& file = Engine::FileSystem.GetFile(path);
            return file.IsValid() ? &file : nullptr;
        }

        if (!create) return nullptr;

        Engine::FileHandle& file = Engine::FileSystem.CreateFile(path, IndexFileSize);
        if (!file.IsValid()) return nullptr;
        else return &file;
    }

    static void AddToIndex(const Region& r) {
        Engine::FileHandle* file = OpenIndex(true);
        if (!file) { Logger.Crit("(World) Couldn't open world index!"); return; }

        u32 count = 0U;

        if (file->Read(&count, sizeof(count), 0U) == Engine::FSResult::Ok && count < MaxIndexedRegions) {
            if (file->Write(&r, sizeof(Region), sizeof(u32) + count * sizeof(Region)) == Engine::FSResult::Ok) {
                count++;
                file->Write(&count, sizeof(count), 0U);
            }
        } else Logger.Warn("(World) World index full/unreadable, DeleteWorld will miss!");

        Engine::Delete<Engine::FileHandle>(file);
    }

    static Engine::FileHandle* OpenCache(const Region& r, CacheFileHeader& header, bool create = true) {
        char path[50];
        CachePath(path, sizeof(path), r.x, r.y);

        const bool exists = Engine::FileSystem.FileExists(path);
        if (!exists && !create) return nullptr;
        if (!exists) AddToIndex(r);

        Engine::FileHandle& file = exists ? Engine::FileSystem.GetFile(path) : Engine::FileSystem.CreateFile(path, CacheFileSize);

        if (!file.IsValid()) return nullptr;

        if (exists) {
            if (file.Size() != CacheFileSize || 
                file.Read(&header, CacheHeaderSize) != Engine::FSResult::Ok || 
                memcmp(header.Magic, Magic, 16) != 0 ||
                header.Version != CacheFileVersion ||
                header.BytesOfChunk != sizeof(ChunkData) ||
                header.HomeX != r.x || header.HomeY != r.y
            ) {
                const bool gone = file.Delete() == Engine::FSResult::Ok;
                Engine::Delete<Engine::FileHandle>(&file);
                return (gone && create) ? OpenCache(r, header) : nullptr;
            }
        } else {
            header = {};

            memcpy(header.Magic, Magic, 16);
            header.Version = CacheFileVersion;
            header.BytesOfChunk = sizeof(ChunkData);
            header.HomeX = r.x;
            header.HomeY = r.y;

            if (file.Write(&header, CacheHeaderSize) != Engine::FSResult::Ok) {
                Engine::Delete<Engine::FileHandle>(&file);
                return nullptr;
            }
        }

        return &file;
    }


    static inline CacheSlot& OtherSlot(const CacheSlot& slot) {
        return (&slot == &CacheSlots[0]) ? CacheSlots[1] : CacheSlots[0];
    }

    static void CloseFile(CacheSlot& slot) {
        if (slot.cacheFile) {
            Engine::Delete<Engine::FileHandle>(slot.cacheFile);
            slot.cacheFile = nullptr;
        } else return;
    }

    static inline s32 EdgeZone(s32 chunk) {
        const s32 local = chunk - RegionOf(chunk) * ChunkCacheIndependent;
        if (local < ChunkCacheMargin) return -1;
        else if (local >= ChunkCacheIndependent - ChunkCacheMargin) return 1;
        else return 0;
    }


    static void LoadSegment(CacheSlot& slot, u16 seg, const CacheSlot* donor) {
        using Seg = CacheSlot::SegState;
        
        u8 count;
        const u16 first = SegmentStart(seg, count);
        ChunkData* dest = slot.Chunks + first;

        const s32 wx = slot.region.x * ChunkCacheIndependent - ChunkCacheMargin + first % ChunkCacheTotal;
        const s32 wy = slot.region.y * ChunkCacheIndependent - ChunkCacheMargin + first / ChunkCacheTotal;

        s32 from[SegmentMaxLength];
        u8 shared = 0;

        for (u8 i = 0; i < count; i++) {
            from[i] = donor ? SlotIndex(*donor, wx + i, wy) : -1;
            if (from[i] >= 0) shared++;
        }

        bool dirty = false;

        if (shared < count) {
            const Region owner = OwnerOf(wx, wy);
            const u16 home = HomeIndex(wx, wy);

            CacheFileHeader hdr;
            Engine::FileHandle* temp = nullptr;
            Engine::FileHandle* file = slot.cacheFile;

            const u8* gen = slot.Gen;
            if (!SameRegion(owner, slot.region)) {
                temp = OpenCache(owner, hdr, false);
                file = temp;
                gen = hdr.StoredChunks;
            }

            const bool read = file && AnyBit(gen, home, count)
                && file->Read(dest, count * sizeof(ChunkData), ChunkOffset(home)) == Engine::FSResult::Ok;

            for (u8 i = 0U; i < count; i++) {
                if (from[i] >= 0) continue; // donor handles below
                // read gives chunks otherwise
                if (read && GetBit(gen, home + i) && dest[i].x == wx + i && dest[i].y == wy) continue;
                GenerateChunkSafe(wx + i, wy, dest[i]);
                dirty = true;
            }

            // remember: this only deletes the temp handle that was made, not the one in slot
            if (temp) Engine::Delete<Engine::FileHandle>(temp);
        }

        for (u8 i = 0U; i < count; i++) {
                if (from[i] < 0) continue;
                
                dest[i] = donor->Chunks[from[i]];
                if (donor->Present[SegmentOf(from[i])] == Seg::Dirty) dirty = true;
            }

            slot.Present[seg] = dirty ? Seg::Dirty : Seg::Present; 
    }

    static bool FlushSegment(CacheSlot& slot, u16 seg) {
        using Seg = CacheSlot::SegState;
        
        if (slot.Present[seg] != Seg::Dirty) return true;

        u8 count;
        const ChunkData* src = slot.Chunks + SegmentStart(seg, count);
        const Region owner = OwnerOf(src[0].x, src[0].y);
        const u16 home = HomeIndex(src[0].x, src[0].y);

        CacheFileHeader hdr;
        Engine::FileHandle* file = OpenCache(owner, hdr, true);
        if (!file) return false;

        bool ok = file->Write(src, count*sizeof(ChunkData), ChunkOffset(home)) == Engine::FSResult::Ok;
        if (ok) {
            SetBits(hdr.StoredChunks, home, count);
            ok = file->Write(&hdr, CacheHeaderSize, 0U) == Engine::FSResult::Ok;
        }

        Engine::Delete<Engine::FileHandle>(file);

        if (ok) slot.Present[seg] = Seg::Present;
        else Logger.Warn("(World) Couldn't store segment!");

        return ok;
    }

    static bool CoveredByOther(const CacheSlot& slot, u16 seg) {
        const CacheSlot& other = OtherSlot(slot);
        
        if (!other.Chunks || other.state != CacheSlot::State::Ready) return false;

        u8 count;
        const u16 first = SegmentStart(seg, count);
        for (u8 i = 0U; i < count; i++) {
            const ChunkData& c = slot.Chunks[first + i];
            const s32 indx = SlotIndex(other, c.x, c.y);
            if (indx < 0 || other.Present[SegmentOf(indx)] != CacheSlot::SegState::Dirty) return false;
        }
        return true;
    }


    static void BeginLoad(CacheSlot& slot, const Region& reg) {
        CloseFile(slot);
        slot.region = reg;
        slot.Cursor = 0U;
        for (u16 i = 0U; i < ChunkSegmentTotal; i++) slot.Present[i] = CacheSlot::SegState::Missing;

        CacheFileHeader hdr;
        slot.cacheFile = OpenCache(reg, hdr, false);
        if (slot.cacheFile) memcpy(slot.Gen, hdr.StoredChunks, ChunkGenBytes);
        else Engine::Memset(slot.Gen, 0U, ChunkGenBytes);

        slot.state = CacheSlot::State::Loading;
    }

    static void BeginFlush(CacheSlot& slot) {
        CloseFile(slot);
        slot.Cursor = 0U;
        slot.state = CacheSlot::State::Flushing;
    }

    // both loading and flushing
    static void StepSlot(CacheSlot& slot, u16 budget) {
        if (slot.state == CacheSlot::State::Loading) {
            const CacheSlot& other = OtherSlot(slot);
            const CacheSlot* donor = Active(other) ? &other : nullptr;
            while (budget > 0 && slot.Cursor < ChunkSegmentTotal) {
                LoadSegment(slot, slot.Cursor++, donor);
                budget--;
            }
            if (slot.Cursor >= ChunkSegmentTotal) {
                CloseFile(slot);
                slot.state = CacheSlot::State::Ready;
            }
        }
        else if (slot.state == CacheSlot::State::Flushing) {
            while (budget > 0 && slot.Cursor < ChunkSegmentTotal) {
                const u16 seg = slot.Cursor++;
                if (slot.Present[seg] != CacheSlot::SegState::Dirty || CoveredByOther(slot, seg)) continue;
                FlushSegment(slot, seg);
                budget--;
            }
            if (slot.Cursor >= ChunkSegmentTotal) slot.state = CacheSlot::State::Empty;
        }
    }

    // FINISH NOW!!!
    static void Finish(CacheSlot& slot) { StepSlot(slot, u16m); }

    static void CommitChunk(const ChunkData& chunk) {
        using Seg = CacheSlot::SegState;
        for (CacheSlot& slot : CacheSlots) {
            if (!slot.Chunks || slot.state == CacheSlot::State::Empty) continue;

            const s32 indx = SlotIndex(slot, chunk.x, chunk.y);
            if (indx < 0) continue;
            const u16 seg = SegmentOf(indx);
            if (slot.Present[seg] == Seg::Missing) continue;
            slot.Chunks[indx] = chunk;
            slot.Present[seg] = Seg::Dirty;

            // if past the modified seg, go back!
            if (slot.state == CacheSlot::State::Flushing && slot.Cursor > seg)
                slot.Cursor = seg;
        }
    }

    static inline void CommitView() {
        for (u8 i = 0U; i < LocalChunkAmount; i++)
            if (!WorldViewDirty[i]) continue;
            else { CommitChunk(WorldView[i]); WorldViewDirty[i] = false; }
    }

    // true on success
    static inline bool FetchChunk(s32 x, s32 y, ChunkData& out) {
        if (CurrentSlot < 0 || !Active(CacheSlots[CurrentSlot])) return false;

        const s32 indx = SlotIndex(CacheSlots[CurrentSlot], x, y);
        if (indx < 0) return false;
        out = CacheSlots[CurrentSlot].Chunks[indx];
        return true;
    }

    static inline bool ViewInside(const CacheSlot& slot) {
        return SlotIndex(slot, Camera.x - 1, Camera.y - 1) >= 0 && SlotIndex(slot, Camera.x + 1, Camera.y + 1) >= 0;
    }

    // ifn't camera in region o' cur slot
    static void EnterRegion(const Region& home) {
        const bool mustSwitch = CurrentSlot < 0 || !ViewInside(CacheSlots[CurrentSlot]);
        CacheSlot* next = nullptr;


        for (CacheSlot& slot : CacheSlots)
            if ((slot.state == CacheSlot::State::Loading || slot.state == CacheSlot::State::Ready)
                && SameRegion(slot.region, home)) next = &slot;
        
        if (!next) {
            CacheSlot& spare = CacheSlots[CurrentSlot < 0 ? 0 : 1 - CurrentSlot];
            if (spare.state == CacheSlot::State::Loading || spare.state == CacheSlot::State::Ready)
                BeginFlush(spare);
            if (spare.state != CacheSlot::State::Empty) {
                if (!mustSwitch) return;
                Finish(spare);
            }
            BeginLoad(spare, home);
            next = &spare;
        }

        if (next->state != CacheSlot::State::Ready) {
            if (!mustSwitch) return;
            Finish(*next);
        }
        //if (CurrentSlot >= 0) BeginFlush(CacheSlots[CurrentSlot]);
        CurrentSlot = static_cast<s32>(next - CacheSlots);
    }

    static void UpdateCaches() {
        for (CacheSlot& slot : CacheSlots) 
            StepSlot(slot, SegmentsPerUpdate);

        const Region home = OwnerOf(Camera.x, Camera.y);
        if (CurrentSlot < 0 || !SameRegion(CacheSlots[CurrentSlot].region, home)) {
            EnterRegion(home);

            if (!SameRegion(CacheSlots[CurrentSlot].region, home)) 
                return;
        }
        
        const s32 zx = EdgeZone(Camera.x);
        const s32 zy = EdgeZone(Camera.y);
        if (!zx && !zy) return;

        CacheSlot& spare = CacheSlots[1 - CurrentSlot];
        const Region wantX = { home.x + zx, home.y };
        const Region wantY = { home.x, home.y + zy };


        if (spare.state == CacheSlot::State::Loading || spare.state == CacheSlot::State::Ready) {
            const bool useful = (zx && SameRegion(spare.region, wantX)) || (zy && SameRegion(spare.region, wantY));
            if (!useful) BeginFlush(spare);
        }
        else if (spare.state == CacheSlot::State::Empty)
            BeginLoad(spare, zx ? wantX : wantY);
        
    }

    // main routines (tha promisas) ------

    void InitWorld() {
        ChunkData* buf = Engine::Malloc<ChunkData>(ChunkCacheArea*2, Engine::MemType::External);
        if (!buf) {
            Logger.Crit("Could not allocate memory required for world!");
            return;
        }
        CacheSlots[0].Chunks = buf;
        CacheSlots[1].Chunks = buf + ChunkCacheArea;
    }
    
    // HELPERS -------------
    static inline void RenderChunk(const u8 chunk, const PixelOffset start_cx, PixelOffset cy) {
        if ((start_cx + ChunkPixels < 0)  || (cy + ChunkPixels < 0))    return;
        if ((start_cx > Engine::screen_x) || (cy > Engine::screen_y))   return;
        
        u16 indx = 0;
        for (u8 row = 0; row < ChunkSize; row++) {
            PixelOffset cx = start_cx;
            for (u8 col = 0; col < ChunkSize; col++) {
                Engine::DrawSprite(cx, cy, Tiles[TileSpriteIndx(WorldView[chunk].Tiles[indx])][0], TileSize);
                indx++;
                cx += TileSize;
            }
            cy += TileSize;
        }
    }

    // yapping removed :)
    void UpdateWorld() {  
        if (!CacheSlots[0].Chunks) {
            Logger.Warn("Skipping world update since Caches are absent");
            return;
        }

        UpdateCaches();

        if (!WorldViewInitialized) {
            u8 indx = 0;
            for (WorldAxis dy = -1; dy <= 1; dy++) {
                for (WorldAxis dx = -1; dx <= 1; dx++) {
                    if (!FetchChunk(Camera.x + dx, Camera.y + dy, WorldView[indx]))
                        GenerateChunkSafe(Camera.x + dx, Camera.y + dy, WorldView[indx]);
                    WorldViewDirty[indx] = false; // stale edit flags from before a Regen must not survive
                    indx++;
                }
            }

            LastCameraX = Camera.x;
            LastCameraY = Camera.y;
            WorldViewInitialized = true;
            return;
        }

        // get out as soon as possible
        if (Camera.x == LastCameraX && Camera.y == LastCameraY) return;
        
        // Should insted look up inside the cache. If it crosses into
        ChunkData NewView[LocalChunkAmount];
        bool Reused[LocalChunkAmount] = {};
        bool NewDirty[LocalChunkAmount] = {};
        
        u8 indx = 0;
        for (WorldAxis dy = -1; dy <= 1; dy++) {
            for (WorldAxis dx = -1; dx <= 1; dx++) {
                const WorldAxis TargetX = Camera.x + dx;
                const WorldAxis TargetY = Camera.y + dy;

                // Is it here already?
                bool Found = false;
                for (u8 old = 0; old < LocalChunkAmount; old++) {
                    if (!Reused[old] && WorldView[old].x == TargetX && WorldView[old].y == TargetY) {
                        NewView[indx] = WorldView[old];
                        NewDirty[indx] = WorldViewDirty[old];
                        Reused[old] = true;
                        Found = true;
                        break;
                    }
                }

                if (!Found && !FetchChunk(TargetX, TargetY, NewView[indx])) {
                    GenerateChunkSafe(TargetX, TargetY, NewView[indx]);
                }

                indx++;
            }
        }

        for (u8 old = 0; old < LocalChunkAmount; old++)
            if (!Reused[old] && WorldViewDirty[old]) CommitChunk(WorldView[old]);

        for (u8 i = 0; i < LocalChunkAmount; i++) {
            WorldView[i] = NewView[i];
            WorldViewDirty[i] = NewDirty[i];
        }

        LastCameraX = Camera.x;
        LastCameraY = Camera.y;
    }

    void RenderWorld() {
        const PixelOffset cx = Engine::centre_x - Camera.cx - ChunkPixels;
        const PixelOffset cy = Engine::centre_y - Camera.cy - ChunkPixels;

        PixelOffset tx = cx;
        PixelOffset ty = cy;

        u8 chunk = 0;
        for (u8 chunk_y = 0; chunk_y < 3; chunk_y++) {
            tx = cx;
            for (u8 chunk_x = 0; chunk_x < 3; chunk_x++) {
                RenderChunk(chunk, tx, ty);
                tx += ChunkPixels;
                chunk++;
            }
            ty += ChunkPixels;
        }
    }

    bool SaveWorld() {
        if (!CacheSlots[0].Chunks) {
            Logger.Crit("(World) Can't store world without cache");
            return false;
        }

        CommitView();

        bool ok = true;
        for (CacheSlot& slot : CacheSlots) {
            if (slot.state == CacheSlot::State::Loading || slot.state == CacheSlot::State::Flushing)
                Finish(slot);
            if (slot.state != CacheSlot::State::Ready) continue;
            for (u16 seg = 0U; seg < ChunkSegmentTotal; seg++)
                if (!FlushSegment(slot, seg)) ok = false;
        }
        return ok;
    }

    void DestroyWorld() {
        if (CacheSlots[0].Chunks) SaveWorld();
        for (CacheSlot& slot : CacheSlots) {
            CloseFile(slot);
            slot.state = CacheSlot::State::Empty;
        }
        CurrentSlot = -1;
        Engine::Free<ChunkData>(CacheSlots[0].Chunks);
        CacheSlots[0].Chunks = CacheSlots[1].Chunks = nullptr;
    }

    void RegenWorld() {
        for (CacheSlot& slot : CacheSlots) {
            CloseFile(slot);
            slot.state = CacheSlot::State::Empty;
        }

        CurrentSlot = -1;

        WorldViewInitialized = false;
    }

    void DeleteWorld() {
        constexpr u32 PerBatch = 12U;
        RegenWorld(); // force closing;
        
        Engine::FileHandle* indxf = OpenIndex(false);
        if (!indxf) return; // no indxf, no deleting anything
        
        Region regs[PerBatch];
        char path[50];

        u32 count = 0U;
        if (indxf->Read(&count, sizeof(count), 0U) != Engine::FSResult::Ok) count = 0U;
        if (count > MaxIndexedRegions) count = MaxIndexedRegions; // corrupt count or old count, override!

        u32 i = 0U;
        while (i < count) {
            const u32 batch = (count - i < PerBatch) ? count - i : PerBatch;
            const u32 offset = sizeof(u32) + i * sizeof(Region);

            if (indxf->Read(regs, batch * sizeof(Region), offset) != Engine::FSResult::Ok) {
                i += batch;
                continue;
            }

            for (u32 j = 0U; j < batch; j++) {
                CachePath(path, sizeof(path), regs[j].x, regs[j].y);
                if (!Engine::FileSystem.FileExists(path))
                    continue;
                
                Engine::FileHandle& cachef = Engine::FileSystem.GetFile(path);
                if (cachef.IsValid())
                    cachef.Delete();
                Engine::Delete<Engine::FileHandle>(&cachef);
            }
            i += batch;
        }

        indxf->Delete();
        Engine::Delete<Engine::FileHandle>(indxf);

    }
}