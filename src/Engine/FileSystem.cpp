/*
    Copyright (c) 2026 BinF Developers
    Licensed under the Apache License, Version 2.0
*/
#include <BinF/Engine.hpp>
#include <BinF/Engine/Internal.hpp>
#include <BinF/Engine/FileSystem.hpp>
#include <Fri3d.h>
#if BINF_PLATFORM == FRI3D2026 || BINF_PLATFORM == FRI3D2024
#include <SPI.h>
#include <SD.h>
#elif BINF_PLATFORM == DESKTOP_SDL
#include <SDL3/SDL.h>
#endif

// HATE.

// TODO: make rename actually move files

/* 
    A bit of history,
    
    This part of BinF is so "fun" that it took almost two weeks of work.
    
    Because abstraction was needed, and would've payed off if I already wrote 
        file reading into the game, this was created.
    
    The initial idea was to have a file table... but that was before I was 
        informed that SD already has its own fs, which put all the work I did 
        straight into the /lib part of the project as BFFR (unmaintained right now).
    
    There are two ways to use files, FileIDs and FileHandles. Preferably, one would 
        use FileHandles, as they abstract IDs more "safely" (intent, not promise)
    By default, the backend assumes you want to read, and thus defaults to read-only 
        after each write operation (because a common state is easier to manage)
    
    THANKFULLY, SDL uses ptrs and SD's Files can be checked plainly, 
        thus the backend can easily check if(file) ^^
*/

namespace BinF::Engine {
    static char* TruePathName = Calloc<char>(MaxFileName);
    using FileName = char[FILENAME_MAX];
    
    FileHandle InvalidFile = FileHandle();

    static inline FSResult 
    CouldNotCreate(FilePath path) {
        Logger.Error("(FileSys) Couldn't Create %s", path);
        return FSResult::IOError;
    }

    #if BINF_PLATFORM == DESKTOP_SDL
    static char BasePath[512] = { 0 };
    static char* TruePathNameA  = nullptr;
    static char* TruePathNameB  = nullptr;

    static inline FilePath TruePath(FilePath path, char* buf=TruePathNameA) {
        snprintf(buf, MaxFileName + strlen(BasePath) + 1, "%s%s", BasePath, path + 1);
        return buf;
    }

    static inline bool EnsureFileExists(FilePath realPath) {
        char dir[MaxFileName + sizeof(BasePath)];
        strncpy(dir, realPath, sizeof(dir) - 1);
        dir[sizeof(dir) - 1] = '\0';

        char* lastSlash = strrchr(dir, '/');
        if (lastSlash) {
            *lastSlash = '\0';
            if (dir[0] && !SDL_CreateDirectory(dir)) {
                Logger.Error("(FileSys) Couldn't create directory %s: %s", dir, SDL_GetError());
                return false;
            }
        }

        if (!SDL_GetPathInfo(realPath, nullptr)) {
            SDL_IOStream* create = SDL_IOFromFile(realPath, "wb");
            if (!create) {
                Logger.Error("(FileSys) Couldn't create %s: %s", realPath, SDL_GetError());
                return false;
            }
            SDL_CloseIO(create);
        }
        return true;
    }
    #endif

    // FileHandle Impl ---------------------------------
    FileHandle::~FileHandle() {
        if (IsValid()) m_fs.FreeID(m_id);
    }

    bool FileHandle::IsValid() const {
        return (m_id != FileInvalid /* always spare calls ;) */ && m_fs.IdValid(m_id));
    }

    u32 FileHandle::Size() const {
        return m_fs.FileSize(m_id);
    }

    FSResult FileHandle::Read(void*dest, u32 size, u32 offset) const {
        return m_fs.ReadFile(m_id, dest, size, offset);
    }

    FSResult FileHandle::Write(const void*dat, u32 size, u32 offset) const {
        return m_fs.WriteFile(m_id, dat, size, offset);
    }

    FSResult FileHandle::Rename(FilePath path) const {
        return m_fs.RenameFile(m_id, path);
    }

    FSResult FileHandle::Delete() {
        FSResult rs = m_fs.DeleteFile(m_id);
        if (rs != FSResult::Ok)
            Logger.Error("(FileSys) Deleting file (id:%hhu) error '%u'", m_id, rs);
        m_id = FileInvalid; // discard id always (if something goes wrong, it probably doesn't matter)
        return rs;
    }

    bool FileHandle::ShouldFree() const {
        return !(this == &InvalidFile);
    }




    // FileSys Impl ------------------------------------

    FileSystemClass::FileSystemClass() : m_State{FSState::Good}, m_Impl{FileSysImpl()} { }
    FileSystemClass::~FileSystemClass() {
        Free<char>(m_Impl.Buffer);
    }

    FSState FileSystemClass::Begin() {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        m_Impl.Buffer = Calloc<char>(MaxFileSize, MemType::External);
        if (!m_Impl.Buffer) {
            Logger.Crit("(FileSys) Failed to allocate buffer of size %u (bytes)", sizeof(char)*MaxFileSize);
            return Bad();
        }
        
        if (
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            !SD.begin(PIN_SDCARD_CS, GetSPI(), SPI_FREQUENCY, "/binf", MaxOpenFiles, true)
            #elif BINF_PLATFORM == DESKTOP_SDL
            false
            #else
            true
            #error (BinF::Engine::FileSys) FileSys not implimented for platform
            #endif
        ) {
            Logger.Crit("(FileSys) Failed to init FileSystem");
            return Bad();
        }

        #if BINF_PLATFORM == DESKTOP_SDL
        char* pref = SDL_GetPrefPath("BinaryFactorium", "Game");
        if (!pref) {
            Logger.Crit("(FileSys) Failed to resolve app data directory: %s", SDL_GetError());
            return Bad();
        }
        strncpy(BasePath, pref, sizeof(BasePath) - 1);
        SDL_free(pref); // not Free since we never made it

        const u32 pathBufSize = MaxFileName + strlen(BasePath) + 1;
        TruePathNameA = Calloc<char>(pathBufSize);
        TruePathNameB = Calloc<char>(pathBufSize);
        if (!TruePathNameA || !TruePathNameB) {
            Logger.Crit("(FileSys) Failed to allocate path buffers");
            return Bad();
        }
        #endif

        m_State = FSState::Good;
        return FSState::Good;
    }

    FSState FileSystemClass::State() const { return m_State; }

    FileID FileSystemClass::NewFileID(FilePath path) {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        if (path && PathValid(path))
        for (u16 i = 0; i < MaxOpenFiles; i++) {
            if (m_Impl.FileNames[i][0] == '\0') {
                strcpy(&m_Impl.FileNames[i][0], path);

                #if BINF_PLATFORM == DESKTOP_SDL
                if (!FileExists(path)) EnsureFileExists(TruePath(path));

                m_Impl.Files[i] = SDL_IOFromFile(TruePath(path), "rb");
                
                #elif BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
                if (!FileExists(path)) {
                    File temp = SD.open(path, FILE_APPEND, true);
                    if (temp) temp.close();
                }

                m_Impl.Files[i] = SD.open(path, FILE_READ);
                
                #endif

                
                if (!m_Impl.Files[i]) {
                    m_Impl.FileNames[i][0] = '\0';
                    return FileInvalid;
                } else return i+1;
            }
        }
        return FileInvalid;
    }

    FSState FileSystemClass::Bad() {
        return m_State = FSState::Bad;
    }

    bool FileSystemClass::PathValid(FilePath path) const {
        const u32 length = strlen(path);
        if (length > MaxFileName) return false;
        if (*path != '/') return false;
        return true;
    }

    bool FileSystemClass::IdValid(FileID id) const {
        if (id-- == FileInvalid) return false;
        if (id >= MaxOpenFiles) return false;
        return m_Impl.FileNames[id][0] != '\0';
    }

    FileID FileSystemClass::GetFileID(FilePath path) {
        if (PathValid(path)) return NewFileID(path);
        else return FileInvalid;
    }

    bool FileSystemClass::FileExists(FilePath path) const {
        if (!PathValid(path)) return false;
        
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        return 
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            SD.exists(path);
        #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetPathInfo(TruePath(path), nullptr);
        #endif
    }

    FSResult FileSystemClass::FreeID(FileID id) {
        if (!IdValid(id--))
            return FSResult::NotFound;
        m_Impl.FileNames[id][0] = '\0';
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        if (m_Impl.Files[id]) 
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            m_Impl.Files[id].close();
            #elif BINF_PLATFORM == DESKTOP_SDL
            {
                SDL_CloseIO(m_Impl.Files[id]);
                m_Impl.Files[id] = nullptr;
            }
            #endif
        return FSResult::Ok;
    }

    u32 FileSystemClass::FileSize(FilePath path) const {
        if (!PathValid(path)) return 0U;
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        File t_File=SD.open(path);
        #elif BINF_PLATFORM == DESKTOP_SDL
        SDL_IOStream* t_File = SDL_IOFromFile(TruePath(path), "rb");
        #endif

        if (!t_File) return 0U;

        
        u32 t_siz = 
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            t_File.size();
        t_File.close();
        #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetIOSize(t_File);
        SDL_CloseIO(t_File);
        #endif
        return t_siz;
    }

    u32 FileSystemClass::FileSize(FileID id) const {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        if (IdValid(id--))
            return 
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            m_Impl.Files[id].size();
            #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetIOSize(m_Impl.Files[id]);
            #endif
        else return 0U;
    }

    FSResult FileSystemClass::ReadFile(FileID id, void* dest, u32 size, const u32 offset) {
        if (!IdValid(id--)) return FSResult::NotFound;
        if (!m_Impl.Files[id]) return FSResult::IOError;

        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif

        if (!size) size = offset ? 
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            m_Impl.Files[id].size() 
            #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetIOSize(m_Impl.Files[id])
            #endif
            - offset : 
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            m_Impl.Files[id].size() 
            #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetIOSize(m_Impl.Files[id])
            #endif
            ;
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        if (!m_Impl.Files[id].seek(offset) ||
            m_Impl.Files[id].read((u8*)dest, size) != size)
            return FSResult::IOError;

        
        #elif BINF_PLATFORM == DESKTOP_SDL
        if (SDL_SeekIO(m_Impl.Files[id], offset, SDL_IO_SEEK_SET) < 0)
            return FSResult::IOError;
        if (SDL_ReadIO(m_Impl.Files[id], dest, size) != size)
            return FSResult::IOError;
        #endif
        return FSResult::Ok;
    }

    FSResult FileSystemClass::WriteFile(FileID id, const void* data, u32 size, u32 offset) {
        if (!IdValid(id--)) return FSResult::NotFound;
        if (!m_Impl.Files[id]) return FSResult::IOError;
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif

        if (!size) size = offset ? 
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
                m_Impl.Files[id].size()
            #elif BINF_PLATFORM == DESKTOP_SDL
                SDL_GetIOSize(m_Impl.Files[id])
            #endif
            - offset :
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
                m_Impl.Files[id].size();
            #elif BINF_PLATFORM == DESKTOP_SDL
                SDL_GetIOSize(m_Impl.Files[id]);
            #endif


        if (size+offset > MaxFileSize) return FSResult::NoSpace;
        
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        m_Impl.Files[id].close();
        m_Impl.Files[id] = SD.open(m_Impl.FileNames[id], "r+");
        #elif BINF_PLATFORM == DESKTOP_SDL
        SDL_CloseIO(m_Impl.Files[id]);
        m_Impl.Files[id] = SDL_IOFromFile(TruePath(m_Impl.FileNames[id]), "r+b");
        #endif
        
        // error checks
        if (!m_Impl.Files[id]) return FSResult::IOError;
        /* previously also checked for "available for write" in FRI3D badges, 
            but std Arduino doesn't implement it, thus it always returned 0 
        */


        FSResult res = FSResult::Ok;

        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        if (!m_Impl.Files[id].seek(offset) || m_Impl.Files[id].write((const u8*)data, size) != size) {
            Logger.Error("(FileSys) Write Error '%d'", m_Impl.Files[id].getWriteError());
            res = FSResult::IOError;
        }
        m_Impl.Files[id].close();
        m_Impl.Files[id] = SD.open(m_Impl.FileNames[id]);
        #elif BINF_PLATFORM == DESKTOP_SDL
        if (SDL_SeekIO(m_Impl.Files[id], offset, SDL_IO_SEEK_SET) < 0 || 
            SDL_WriteIO(m_Impl.Files[id], data, size) != size) 
        {
            Logger.Error("(FileSys) Write Error '%s'", SDL_GetError());
            res = FSResult::IOError;
        }
        SDL_CloseIO(m_Impl.Files[id]);
        m_Impl.Files[id] = SDL_IOFromFile(TruePath(m_Impl.FileNames[id]), "rb");
        #endif

        
        return m_Impl.Files[id] ? res : FSResult::IOError;
    }

    FSResult FileSystemClass::RenameFile(FileID id, FilePath path) {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif
        if (!IdValid(id--)) return FSResult::NotFound;
        if (
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            !SD.rename(m_Impl.FileNames[id], path)
            #elif BINF_PLATFORM == DESKTOP_SDL
            !SDL_RenamePath(TruePath(m_Impl.FileNames[id]), TruePath(path, TruePathNameB))
            #endif
        ) {
            Bad();
            return FSResult::IOError;
        }
        
        strcpy(m_Impl.FileNames[id], path);

        return FSResult::Ok;
    }

    FSResult FileSystemClass::DeleteFile(FileID id) {
        if (!IdValid(id--)) return FSResult::NotFound;
        
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif

        if (m_Impl.Files[id]) 
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            m_Impl.Files[id].close();
        
        if (!SD.remove(m_Impl.FileNames[id])) {
            FreeID(++id);
            return FSResult::IOError;
        }
        
        #elif BINF_PLATFORM == DESKTOP_SDL
            {
                SDL_CloseIO(m_Impl.Files[id]);
                m_Impl.Files[id] = nullptr;
            }
        
        if (!SDL_RemovePath(TruePath(m_Impl.FileNames[id]))) {
            FreeID(++id);
            return FSResult::IOError;
        }
        #endif
            

        return FreeID(++id);
    }

    FileHandle& FileSystemClass::GetFile(FilePath path) {
        const FileID newid = GetFileID(path);
        if (newid == FileInvalid) return InvalidFile;
        return *New<FileHandle>(*this, newid);
    }

    FileHandle& FileSystemClass::CreateFile(FilePath path, u32 size) {
        #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
        WaitForSPI();
        #endif

        /* This is an invalid opperation! */
        if (
            #if BINF_PLATFORM == FRI3D2024 || BINF_PLATFORM == FRI3D2026
            SD.exists(path)
            #elif BINF_PLATFORM == DESKTOP_SDL
            SDL_GetPathInfo(TruePath(path), nullptr)
            #endif
        ) return InvalidFile;

        const FileID newid = GetFileID(path);
        if (newid == FileInvalid) return InvalidFile;

        if (size)
        if (WriteFile(newid, m_Impl.Buffer, size, 0) != FSResult::Ok) {
            DeleteFile(newid);
            return InvalidFile;
        }

        return *New<FileHandle>(*this, newid);
    }
    
}