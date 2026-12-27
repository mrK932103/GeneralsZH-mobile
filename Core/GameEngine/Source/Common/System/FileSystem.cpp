/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright(C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   WSYS Library
//
// Module:    IO
//
// File name: IO_FileSystem.cpp
//
// Created:   4/23/01
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/file.h"
#include "Common/FileSystem.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/GameAudio.h"
#include "Common/LocalFileSystem.h"
#include "Common/GXManagedMods.h"
#include "Common/PerfTimer.h"

#include "Lib/PathUtil.h"


DECLARE_PERF_TIMER(FileSystem)

//----------------------------------------------------------------------------
//         Externals
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Defines
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Types
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Data
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Public Data
//----------------------------------------------------------------------------

//===============================
// TheFileSystem
//===============================
/**
  *	This is the FileSystem's singleton class. All file access
	* should be through TheFileSystem, unless code needs to use an explicit
	* File or FileSystem derivative.
	*
	* Using TheFileSystem->open and File exclusively for file access, particularly
	* in library or modular code, allows applications to transparently implement
	* file access as they see fit. This is particularly important for code that
	* needs to be shared between applications, such as games and tools.
	*/
//===============================

FileSystem	*TheFileSystem = nullptr;

//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------


// Resolve Reforged-style M<n>~ source-qualified read paths to the Android
// launcher's managed-mod order (highest priority first). Ordinary paths remain
// on the legacy global filesystem path.
static Bool gxSplitManagedModPath(const Char* filename, size_t* modIndex, AsciiString* bareFilename)
{
	if (filename == nullptr || modIndex == nullptr || bareFilename == nullptr)
		return FALSE;
	const Char* base = filename;
	for (const Char* scan = filename; *scan != '\0'; ++scan)
		if (*scan == '/' || *scan == '\\')
			base = scan + 1;
	const Char* p = base;
	if (*p != 'M' && *p != 'm')
		return FALSE;
	++p;
	if (*p < '0' || *p > '9')
		return FALSE;
	size_t index = 0;
	while (*p >= '0' && *p <= '9')
	{
		const size_t digit = static_cast<size_t>(*p - '0');
		if (index > (static_cast<size_t>(-1) - digit) / 10)
			return FALSE;
		index = index * 10 + digit;
		++p;
	}
	if (*p != '~' || index == 0 || p[1] == '\0')
		return FALSE;
	std::string bare(filename, static_cast<size_t>(base - filename));
	bare += p + 1;
	*modIndex = index;
	*bareFilename = AsciiString(bare.c_str());
	return TRUE;
}

static Bool gxManagedModFolder(size_t oneBasedIndex, AsciiString* folder)
{
	const std::vector<std::string>& folders = GXManagedMods::folders();
	if (folder == nullptr || oneBasedIndex == 0 || oneBasedIndex > folders.size())
		return FALSE;
	*folder = AsciiString(folders[oneBasedIndex - 1].c_str());
	return TRUE;
}

//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------


//============================================================================
// FileSystem::FileSystem
//============================================================================

FileSystem::FileSystem()
	: m_focus(FILE_FOCUS_ALL)
{
}

// Reforged's FILE_FOCUS model: the selected mod's loose files and isolated
// archive root form one file view. Android maps the zero-based focus index to
// the launcher's mods_active.txt order (highest priority first).
void FileSystem::setFocus(Int focus)
{
	const size_t modCount = GXManagedMods::folders().size();
	if (focus != FILE_FOCUS_ALL && focus != FILE_FOCUS_RETAIL
		&& (focus < 0 || static_cast<size_t>(focus) >= modCount))
		return;

	m_focus = focus;
	if (TheArchiveFileSystem != nullptr)
		TheArchiveFileSystem->setFocus(focus);
#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
	FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
	m_fileExist.clear();
#endif
}

AsciiString FileSystem::modFolderFile(Int mod, const AsciiString& filename) const
{
	const std::vector<std::string>& folders = GXManagedMods::folders();
	if (mod < 0 || static_cast<size_t>(mod) >= folders.size())
		return AsciiString::TheEmptyString;

	AsciiString path(folders[static_cast<size_t>(mod)].c_str());
	if (!path.endsWith("/") && !path.endsWith("\\"))
		path.concat('/');
	path.concat(filename);
	return TheLocalFileSystem != nullptr && TheLocalFileSystem->doesFileExist(path.str())
		? path : AsciiString::TheEmptyString;
}

AsciiString FileSystem::focusedLooseFile(const AsciiString& filename) const
{
	if (m_focus == FILE_FOCUS_RETAIL)
		return TheLocalFileSystem != nullptr && TheLocalFileSystem->doesFileExist(filename.str())
			? filename : AsciiString::TheEmptyString;
	if (m_focus >= 0)
		return modFolderFile(m_focus, filename);
	return AsciiString::TheEmptyString;
}

//============================================================================
// FileSystem::~FileSystem
//============================================================================

FileSystem::~FileSystem()
{

}

//============================================================================
// FileSystem::init
//============================================================================

void		FileSystem::init()
{
	TheLocalFileSystem->init();
	TheArchiveFileSystem->init();
	TheArchiveFileSystem->setFocus(m_focus);
}

//============================================================================
// FileSystem::update
//============================================================================

void		FileSystem::update()
{
	USE_PERF_TIMER(FileSystem)
	TheLocalFileSystem->update();
	TheArchiveFileSystem->update();
}

//============================================================================
// FileSystem::reset
//============================================================================

void		FileSystem::reset()
{
	USE_PERF_TIMER(FileSystem)
	TheLocalFileSystem->reset();
	TheArchiveFileSystem->reset();
}

//============================================================================
// FileSystem::open
//============================================================================

File*		FileSystem::openFile( const Char *filename, Int access, size_t bufferSize, FileInstance instance )
{
	USE_PERF_TIMER(FileSystem)
	File *file = nullptr;

	// Source-qualified reads must not fall through to another mod's merged entry.
	if ((access & File::CREATE) == 0)
	{
		size_t modIndex = 0;
		AsciiString bareFilename;
		if (gxSplitManagedModPath(filename, &modIndex, &bareFilename))
		{
			AsciiString folder;
			return gxManagedModFolder(modIndex, &folder) && TheArchiveFileSystem != nullptr
				? TheArchiveFileSystem->openModFile(bareFilename.str(), folder, access, instance) : nullptr;
		}
	}

	const Bool readOnly = (access & (File::WRITE | File::CREATE | File::APPEND | File::TRUNCATE)) == 0;
	if (readOnly && m_focus != FILE_FOCUS_ALL)
	{
		AsciiString loose = focusedLooseFile(AsciiString(filename));
		if (loose.isNotEmpty())
		{
			if (instance == 0)
				return TheLocalFileSystem->openFile(loose.str(), access, bufferSize);
			--instance;
		}
		return TheArchiveFileSystem != nullptr
			? TheArchiveFileSystem->openFile(filename, 0, instance) : nullptr;
	}

	if ( TheLocalFileSystem != nullptr )
	{
		if (instance != 0)
		{
			if (TheLocalFileSystem->doesFileExist(filename))
			{
				--instance;
			}
		}
		else
		{
			file = TheLocalFileSystem->openFile( filename, access, bufferSize );

#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
			if (file != nullptr && (file->getAccess() & File::CREATE))
			{
				FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
				FileExistMap::iterator it = m_fileExist.find(FileExistMap::key_type::temporary(filename));
				if (it != m_fileExist.end())
				{
					++it->second.instanceExists;
					if (it->second.instanceDoesNotExist != ~FileInstance(0))
						++it->second.instanceDoesNotExist;
				}
				else
				{
					m_fileExist[filename];
				}
			}
#endif
		}
	}

	if ( (TheArchiveFileSystem != nullptr) && (file == nullptr) )
	{
		// TheSuperHackers @todo Pass 'access' here?
		file = TheArchiveFileSystem->openFile( filename, 0, instance );
	}

	return file;
}

//============================================================================
// FileSystem::doesFileExist
//============================================================================

Bool FileSystem::doesFileExist(const Char *filename, FileInstance instance) const
{
	USE_PERF_TIMER(FileSystem)

	size_t modIndex = 0;
	AsciiString bareFilename;
	if (gxSplitManagedModPath(filename, &modIndex, &bareFilename))
	{
		AsciiString folder;
		return gxManagedModFolder(modIndex, &folder) && TheArchiveFileSystem != nullptr
			? TheArchiveFileSystem->doesModFileExist(bareFilename.str(), folder, instance) : FALSE;
	}

#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
	// The same virtual filename can resolve to different bytes under each focus.
	// Keep the legacy cache only for the merged view.
	if (m_focus == FILE_FOCUS_ALL)
	{
		FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
		FileExistMap::const_iterator it = m_fileExist.find(FileExistMap::key_type::temporary(filename));
		if (it != m_fileExist.end())
		{
			// Must test instanceDoesNotExist first!
			if (instance >= it->second.instanceDoesNotExist)
				return FALSE;
			if (instance <= it->second.instanceExists)
				return TRUE;
		}
	}
#endif

	if (m_focus != FILE_FOCUS_ALL)
	{
		AsciiString loose = focusedLooseFile(AsciiString(filename));
		if (loose.isNotEmpty())
		{
			if (instance == 0)
				return TRUE;
			--instance;
		}
		return TheArchiveFileSystem != nullptr
			? TheArchiveFileSystem->doesFileExist(filename, instance) : FALSE;
	}

	if (TheLocalFileSystem->doesFileExist(filename))
	{
		if (instance == 0)
		{
#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
			{
				FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
				m_fileExist[filename];
			}
#endif
			return TRUE;
		}

		--instance;
	}

	if (TheArchiveFileSystem->doesFileExist(filename, instance))
	{
#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
		{
			FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
			FileExistMap::mapped_type& value = m_fileExist[filename];
			value.instanceExists = max(value.instanceExists, instance);
		}
#endif
		return TRUE;
	}

#if ENABLE_FILESYSTEM_EXISTENCE_CACHE
	{
		FastCriticalSectionClass::LockClass lock(m_fileExistMutex);
		FileExistMap::mapped_type& value = m_fileExist[filename];
		value.instanceDoesNotExist = min(value.instanceDoesNotExist, instance);
	}
#endif
	return FALSE;
}

//============================================================================
// FileSystem::getFileListInDirectory
//============================================================================
void FileSystem::getFileListInDirectory(const AsciiString& directory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	USE_PERF_TIMER(FileSystem)
	if (m_focus == FILE_FOCUS_ALL)
	{
		TheLocalFileSystem->getFileListInDirectory(AsciiString::TheEmptyString, directory, searchName, filenameList, searchSubdirectories);
		TheArchiveFileSystem->getFileListInDirectory(AsciiString::TheEmptyString, directory, searchName, filenameList, searchSubdirectories);
		return;
	}

	if (m_focus == FILE_FOCUS_RETAIL)
		TheLocalFileSystem->getFileListInDirectory(AsciiString::TheEmptyString, directory, searchName, filenameList, searchSubdirectories);
	else
	{
		const std::vector<std::string>& folders = GXManagedMods::folders();
		if (static_cast<size_t>(m_focus) < folders.size())
		{
			AsciiString folder(folders[static_cast<size_t>(m_focus)].c_str());
			TheLocalFileSystem->getFileListInDirectory(folder, directory, searchName, filenameList, searchSubdirectories);
		}
	}
	TheArchiveFileSystem->getFileListInDirectory(AsciiString::TheEmptyString, directory, searchName, filenameList, searchSubdirectories);
}

// Enumerate only BIG archive entries belonging to one managed mod. Loose files
// are deliberately excluded: they are global overrides, not files owned by a mod.
void FileSystem::getFileListInDirectoryForMod(const AsciiString& modFolder, const AsciiString& directory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	USE_PERF_TIMER(FileSystem)
	TheArchiveFileSystem->getFileListInDirectoryForMod(modFolder, directory, searchName, filenameList, searchSubdirectories);
}

//============================================================================
// FileSystem::getFileInfo
//============================================================================
Bool FileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo, FileInstance instance) const
{
	USE_PERF_TIMER(FileSystem)

	// TheSuperHackers @todo Add file info cache?

	size_t modIndex = 0;
	AsciiString bareFilename;
	if (gxSplitManagedModPath(filename.str(), &modIndex, &bareFilename))
	{
		AsciiString folder;
		return gxManagedModFolder(modIndex, &folder) && TheArchiveFileSystem != nullptr
			? TheArchiveFileSystem->getModFileInfo(bareFilename, folder, fileInfo, instance) : FALSE;
	}

	if (fileInfo == nullptr) {
		return FALSE;
	}
	memset(fileInfo, 0, sizeof(*fileInfo));

	if (m_focus != FILE_FOCUS_ALL)
	{
		AsciiString loose = focusedLooseFile(filename);
		if (loose.isNotEmpty())
		{
			if (instance == 0)
				return TheLocalFileSystem->getFileInfo(loose, fileInfo);
			--instance;
		}
		return TheArchiveFileSystem != nullptr
			? TheArchiveFileSystem->getFileInfo(filename, fileInfo, instance) : FALSE;
	}

	if (TheLocalFileSystem->getFileInfo(filename, fileInfo)) {
		if (instance == 0) {
			return TRUE;
		}

		--instance;
	}

	if (TheArchiveFileSystem->getFileInfo(filename, fileInfo, instance)) {
		return TRUE;
	}

	return FALSE;
}

// Resolve a file instance through the public FileSystem layer. Loose files
// always shadow archive entries, so reserve instance zero for a loose file
// when one exists and shift the exact archive slot by one.
Bool FileSystem::getFileInstanceForArchive(const AsciiString& filename, const AsciiString& archiveFilename, FileInstance *instance) const
{
	if (instance == nullptr || TheArchiveFileSystem == nullptr)
		return FALSE;

	FileInstance archiveInstance = 0;
	if (!TheArchiveFileSystem->getFileInstanceForArchive(filename, archiveFilename, &archiveInstance))
		return FALSE;

	if (TheLocalFileSystem != nullptr && TheLocalFileSystem->doesFileExist(filename.str()))
	{
		if (archiveInstance == ~FileInstance(0))
			return FALSE;
		++archiveInstance;
	}

	*instance = archiveInstance;
	return TRUE;
}

// Resolve a file from any archive belonging to one selected mod folder.
// Preserve loose-file precedence exactly as openFile() does.
Bool FileSystem::getFileInstanceForMod(const AsciiString& filename, const AsciiString& modFolder, FileInstance *instance) const
{
	if (instance == nullptr || TheArchiveFileSystem == nullptr)
		return FALSE;

	FileInstance archiveInstance = 0;
	if (!TheArchiveFileSystem->getFileInstanceForMod(filename, modFolder, &archiveInstance))
		return FALSE;

	if (TheLocalFileSystem != nullptr && TheLocalFileSystem->doesFileExist(filename.str()))
	{
		if (archiveInstance == ~FileInstance(0))
			return FALSE;
		++archiveInstance;
	}

	*instance = archiveInstance;
	return TRUE;
}

// Open/read helpers that deliberately bypass the global merged archive view.
File* FileSystem::openModFile(const Char* filename, const AsciiString& modFolder, Int access, FileInstance instance)
{
	if (TheArchiveFileSystem == nullptr || filename == nullptr)
		return nullptr;
	return TheArchiveFileSystem->openModFile(filename, modFolder, access, instance);
}

Bool FileSystem::doesModFileExist(const Char* filename, const AsciiString& modFolder, FileInstance instance) const
{
	return TheArchiveFileSystem != nullptr && filename != nullptr
		? TheArchiveFileSystem->doesModFileExist(filename, modFolder, instance) : FALSE;
}

Bool FileSystem::getModFileInfo(const AsciiString& filename, const AsciiString& modFolder, FileInfo* fileInfo, FileInstance instance) const
{
	return TheArchiveFileSystem != nullptr
		? TheArchiveFileSystem->getModFileInfo(filename, modFolder, fileInfo, instance) : FALSE;
}

//============================================================================
// FileSystem::createDirectory
//============================================================================
Bool FileSystem::createDirectory(AsciiString directory)
{
	USE_PERF_TIMER(FileSystem)
	if (TheLocalFileSystem != nullptr) {
		return TheLocalFileSystem->createDirectory(directory);
	}
	return FALSE;
}

//============================================================================
// FileSystem::normalizePath
//============================================================================
AsciiString FileSystem::normalizePath(const AsciiString& path)
{
	return TheLocalFileSystem->normalizePath(path);
}

//============================================================================
// FileSystem::isPathInDirectory
//============================================================================
Bool FileSystem::isPathInDirectory(const AsciiString& testPath, const AsciiString& basePath)
{
	AsciiString testPathNormalized = TheFileSystem->normalizePath(testPath);
	AsciiString basePathNormalized = TheFileSystem->normalizePath(basePath);

	if (basePathNormalized.isEmpty())
	{
		DEBUG_CRASH(("Unable to normalize base directory path '%s'.", basePath.str()));
		return false;
	}
	else if (testPathNormalized.isEmpty())
	{
		DEBUG_CRASH(("Unable to normalize file path '%s'.", testPath.str()));
		return false;
	}

#ifdef _WIN32
	const char* pathSep = "\\";
#else
	const char* pathSep = "/";
#endif

	if (!basePathNormalized.endsWith(pathSep))
	{
		basePathNormalized.concat(pathSep);
	}

#ifdef _WIN32
	if (!testPathNormalized.startsWithNoCase(basePathNormalized))
#else
	if (!testPathNormalized.startsWith(basePathNormalized))
#endif
	{
		return false;
	}

	return true;
}

//============================================================================
// FileSystem::removeExtension - Ascii handling variant
//============================================================================
bool FileSystem::removeExtension(AsciiString& path)
{
	if (const Char* ext = getExtension(path.str()))
	{
		path.truncateTo(ext - path.str());
		return true;
	}

	return false;
}

//============================================================================
// FileSystem::removeExtension - Unicode handling variant
//============================================================================
bool FileSystem::removeExtension(UnicodeString& path)
{
	if (const WideChar* ext = getExtension(path.str()))
	{
		path.truncateTo(ext - path.str());
		return true;
	}

	return false;
}
