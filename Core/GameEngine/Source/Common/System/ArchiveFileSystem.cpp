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
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:   Generals
//
// Module:    Game Engine Common
//
// File name: ArchiveFileSystem.cpp
//
// Created:   11/26/01 TR
//
//----------------------------------------------------------------------------

//----------------------------------------------------------------------------
//         Includes
//----------------------------------------------------------------------------

#include "PreRTS.h"
#include "Common/ArchiveFile.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/GlobalData.h"
#include "Common/GXManagedMods.h"
#include "Common/LocalFileSystem.h"
#include "Common/AsciiString.h"
#include "Common/PerfTimer.h"

#include <cstring>
#include <string>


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

ArchiveFileSystem *TheArchiveFileSystem = nullptr;


//----------------------------------------------------------------------------
//         Private Prototypes
//----------------------------------------------------------------------------



//----------------------------------------------------------------------------
//         Private Functions
//----------------------------------------------------------------------------

#if RTS_ZEROHOUR
// Presence turns the community data patch off without removing it -- the
// launcher writes and deletes this, and loadMods() below is the only reader.
static const char* const kCommunityPatchDisableMarker = "gx_no_community_patch.txt";
// Presence mounts the patch even when a data mod is installed; also written by the launcher.
static const char* const kCommunityPatchWithModsMarker = "gx_community_patch_with_mods.txt";
#endif

static AsciiString getBaseFilename(const AsciiString& path)
{
	const char* str = path.str();
	const char* p1 = strrchr(str, '\\');
	const char* p2 = strrchr(str, '/');
	const char* sep = (p1 == nullptr) ? p2 : ((p2 == nullptr) ? p1 : ((p1 > p2) ? p1 : p2));
	return sep ? AsciiString(sep + 1) : path;
}

// GeneralsX @bugfix Android port 19/10/2026 Whether an archive in the game folder is a gameplay mod,
// for keeping the GeneralsOnline community patch out (see loadMods). A '!' archive counts when it
// carries any Data\INI file, as before. Others count only when they define units or game rules:
// Cold War Crisis ships CWC.big, no '!', its generals in Data\INI\Object\CWC\, and the patch
// mounted next to it put its own split INI set on top of the mod's (issue #55). Retail archives carry
// INI too -- the language ones Video.ini and Credits.ini, a patch MappedImages -- but no object or
// rule files outside INIZH.big / INI.big, so those keep the patch for everyone who plays unmodded.
static Bool gxIsGameplayIni(const AsciiString &lowerPath)
{
	static const char *const kRuleFiles[] = {
		"data\\ini\\object\\", "data\\ini\\weapon.ini", "data\\ini\\commandset.ini",
		"data\\ini\\commandbutton.ini", "data\\ini\\playertemplate.ini", "data\\ini\\upgrade.ini",
		"data\\ini\\science.ini", "data\\ini\\specialpower.ini", "data\\ini\\locomotor.ini",
		"data\\ini\\armor.ini", "data\\ini\\gamedata.ini", "data\\ini\\aidata.ini",
	};
	std::string path(lowerPath.str());
	for (size_t i = 0; i < path.size(); ++i)
		if (path[i] == '/')
			path[i] = '\\';
	for (size_t i = 0; i < sizeof(kRuleFiles) / sizeof(kRuleFiles[0]); ++i)
		if (path.compare(0, strlen(kRuleFiles[i]), kRuleFiles[i]) == 0)
			return TRUE;
	return FALSE;
}

static Bool gxIsDataModArchive(const AsciiString &baseName, ArchiveFile *archive)
{
	if (archive == nullptr || baseName.isEmpty())
		return FALSE;
	const Bool bang = baseName.getCharAt(0) == '!';
	if (!bang && (baseName.compareNoCase("INIZH.big") == 0 || baseName.compareNoCase("INI.big") == 0))
		return FALSE;
	FilenameList iniFiles;
	archive->getFileListInDirectory(AsciiString(""), AsciiString(""), AsciiString("*.ini"), iniFiles, TRUE);
	for (FilenameList::const_iterator f = iniFiles.begin(); f != iniFiles.end(); ++f)
	{
		AsciiString lower = *f;
		lower.toLower();
		if (bang ? (lower.startsWith("data\\ini\\") || lower.startsWith("data/ini/")) : gxIsGameplayIni(lower))
			return TRUE;
	}
	return FALSE;
}



//----------------------------------------------------------------------------
//         Public Functions
//----------------------------------------------------------------------------

//------------------------------------------------------
// ArchivedFileInfo
//------------------------------------------------------
ArchiveFileSystem::ArchiveFileSystem()
	: m_focus(FILE_FOCUS_ALL)
{
}

void ArchiveFileSystem::setFocus(Int focus)
{
	if (focus == FILE_FOCUS_ALL || focus == FILE_FOCUS_RETAIL
		|| (focus >= 0 && static_cast<size_t>(focus) < m_managedModRoots.size()))
		m_focus = focus;
}

ArchiveFileSystem::~ArchiveFileSystem()
{
	ArchiveFileMap::iterator iter = m_archiveFileMap.begin();
	while (iter != m_archiveFileMap.end()) {
		ArchiveFile *file = iter->second;
		delete file;
		iter++;
	}
}

void ArchiveFileSystem::loadIntoDirectoryTree(ArchiveFile *archiveFile, Bool overwrite, Bool sortedByName, ArchivedDirectoryInfo* root)
{

	FilenameList filenameList;

	archiveFile->getFileListInDirectory("", "", "*", filenameList, TRUE);

	FilenameListIter it = filenameList.begin();

	while (it != filenameList.end())
	{
		ArchivedDirectoryInfo *dirInfo = root != nullptr ? root : &m_rootDirectory;

		AsciiString path;
		AsciiString token;
		AsciiString tokenizer = *it;
		tokenizer.toLower();
		Bool infoInPath = tokenizer.nextToken(&token, "\\/");

		while (infoInPath && (!token.find('.') || tokenizer.find('.')))
		{
			path.concat(token);
			path.concat('\\');

			ArchivedDirectoryInfoMap::iterator tempiter = dirInfo->m_directories.find(token);
			if (tempiter == dirInfo->m_directories.end())
			{
				dirInfo = &(dirInfo->m_directories[token]);
				dirInfo->m_path = path;
				dirInfo->m_directoryName = token;
			}
			else
			{
				dirInfo = &tempiter->second;
			}

			infoInPath = tokenizer.nextToken(&token, "\\/");
		}

		ArchivedFileLocationMap::iterator fileIt;
		if (sortedByName)
		{
			// Insert by case-insensitive archive filename, matching game folder load
			// order where the alphabetically first archive wins.
			const AsciiString baseName = getBaseFilename(archiveFile->getName());
			std::pair<ArchivedFileLocationMap::iterator, ArchivedFileLocationMap::iterator> range = dirInfo->m_files.equal_range(token);
			fileIt = range.first;
			while (fileIt != range.second && getBaseFilename(fileIt->second->getName()).compareNoCase(baseName) <= 0)
				++fileIt;
		}
		else if (overwrite)
		{
			// When overwriting, try place the new value at the beginning of the key list.
			fileIt = dirInfo->m_files.find(token);
		}
		else
		{
			// Append to the end of the key list.
			fileIt = dirInfo->m_files.end();
		}

		dirInfo->m_files.insert(fileIt, std::make_pair(token, archiveFile));

#if defined(DEBUG_LOGGING) && ENABLE_FILESYSTEM_LOGGING
		{
			const stl::const_range<ArchivedFileLocationMap> range = stl::get_range(dirInfo->m_files, token, 0);
			if (range.distance() >= 2)
			{
				ArchivedFileLocationMap::const_iterator rangeIt0;
				ArchivedFileLocationMap::const_iterator rangeIt1;

				if (overwrite)
				{
					rangeIt0 = range.begin;
					rangeIt1 = std::next(rangeIt0);

					DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s, overwriting same file in %s",
						it->str(),
						rangeIt0->second->getName().str(),
						rangeIt1->second->getName().str()
					));
				}
				else
				{
					rangeIt1 = std::prev(range.end);
					rangeIt0 = std::prev(rangeIt1);

					DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s, overwritten by same file in %s",
						it->str(),
						rangeIt1->second->getName().str(),
						rangeIt0->second->getName().str()
					));
				}
			}
			else
			{
				DEBUG_LOG(("ArchiveFileSystem::loadIntoDirectoryTree - adding file %s, archived in %s", it->str(), archiveFile->getName().str()));
			}
		}
#endif

		it++;
	}
}

// GeneralsX @feature Android port 18/10/2026 The .big files of the mods enabled in the launcher's
// Mods screen (GXManagedMods.h), lowest priority first: the folders in reverse order, and inside a
// folder the files in reverse name order, so that mounting each over the last (overwrite) leaves
// the top mod winning, and inside one mod the first name winning -- the same order the retail rule
// gives '!' archives in the game folder, so a mod moved into mods/ loads exactly the same data.
static void gxManagedModArchives(std::vector<AsciiString> &out)
{
	const std::vector<std::string> &folders = GXManagedMods::folders();
	for (size_t i = folders.size(); i-- > 0;)
	{
		FilenameList files;
		TheLocalFileSystem->getFileListInDirectory(AsciiString(folders[i].c_str()), AsciiString(""),
			AsciiString("*.big"), files, TRUE);
		for (FilenameList::const_reverse_iterator it = files.rbegin(); it != files.rend(); ++it)
			out.push_back(*it);
		fprintf(stderr, "[gxbig] mod folder %s: %u archive(s), priority %u of %u\n", folders[i].c_str(),
			(unsigned)files.size(), (unsigned)(i + 1), (unsigned)folders.size());
	}
	fflush(stderr);
}

// GeneralsX @bugfix Android port 25/10/2026 The launcher's managed mods, mounted by the archive
// file system's init right after the game's own archives -- before GameData.ini and everything else
// is read, as a '!' archive in the game folder is. loadMods() runs after GameData.ini, so a mod in
// mods/ lost its GameData.ini changes (camera, build speeds, game rules) and loaded differently
// from the same archive placed in the game folder.
void ArchiveFileSystem::loadManagedMods()
{
	const std::vector<std::string>& modFolders = GXManagedMods::folders();
	// Reforged keeps the retail tree available while each selected mod owns an isolated tree.
	// Snapshot the already-mounted game archives before adding any launcher-managed mod archives.
	if (m_managedModArchives.empty())
	{
		m_retailRoot = m_rootDirectory;
		m_retailArchives.clear();
		for (ArchiveFileMap::const_iterator archive = m_archiveFileMap.begin(); archive != m_archiveFileMap.end(); ++archive)
			m_retailArchives.push_back(archive->first);
	}
	m_managedModRoots.clear();
	m_managedModRoots.resize(modFolders.size());
	std::vector<AsciiString> managedArchives;
	gxManagedModArchives(managedArchives);
	for (size_t m = 0; m < managedArchives.size(); ++m)
	{
		ArchiveFile *archiveFile = openArchiveFile(managedArchives[m].str());
		fprintf(stderr, "[gxbig] mod %s: %s\n", archiveFile != nullptr ? "loaded" : "FAILED TO OPEN",
			managedArchives[m].str());
		if (archiveFile != nullptr)
		{
			loadIntoDirectoryTree(archiveFile, TRUE);
			// Keep a second, source-local tree alongside the legacy merged view.
			// Runtime callers can now resolve files without seeing sibling mods' overrides.
			const AsciiString archivePath = archiveFile->getPath();
			std::string normalizedArchivePath(archivePath.str());
			for (size_t p = 0; p < normalizedArchivePath.size(); ++p)
				if (normalizedArchivePath[p] == '\\') normalizedArchivePath[p] = '/';
			for (size_t folderIndex = 0; folderIndex < modFolders.size(); ++folderIndex)
			{
				std::string normalizedFolder = modFolders[folderIndex];
				for (size_t p = 0; p < normalizedFolder.size(); ++p)
					if (normalizedFolder[p] == '\\') normalizedFolder[p] = '/';
				while (!normalizedFolder.empty() && normalizedFolder[normalizedFolder.size() - 1] == '/') normalizedFolder.erase(normalizedFolder.size() - 1);
				if (!normalizedFolder.empty() && normalizedArchivePath.size() > normalizedFolder.size()
					&& strncasecmp(normalizedArchivePath.c_str(), normalizedFolder.c_str(), normalizedFolder.size()) == 0
					&& normalizedArchivePath[normalizedFolder.size()] == '/')
				{
					loadIntoDirectoryTree(archiveFile, TRUE, FALSE, &m_managedModRoots[folderIndex]);
					break;
				}
			}
			m_archiveFileMap[managedArchives[m]] = archiveFile;
			m_managedModArchives.push_back(managedArchives[m]);
		}
	}
	fflush(stderr);
}

void ArchiveFileSystem::loadMods()
{

#if RTS_ZEROHOUR
	// GeneralsX @bugfix Android port 13/09/2026 Mount the GeneralsOnline community
	// data patch, which is why this port could not join a single PC-hosted lobby.
	//
	// The lobby gate compares INI checksums, and the two never matched: this port
	// reports 4272612339, every PC lobby reports 2180732466. It was tempting to
	// read that as "the PC players are modded" -- GeneralsOnline's own source even
	// calls 4272612339 VANILLA_INI_CRC -- but it is the other way round. The PC
	// client loads an extra archive nobody installs by hand: the community patch
	// is a data pack it downloads into the user-data folder and mounts on every
	// launch unless explicitly disabled, so 2180732466 is simply what a normal
	// GeneralsOnline install computes, and matching it is not a workaround.
	//
	// Mounted sorted-by-name rather than as an overwrite, which is what the PC
	// client does and what the "500_900_" prefix is for: the patch takes priority
	// over the retail archives because digits sort ahead of letters, and later
	// data packs slot in by number rather than by mount order.
	//
	// The path is the user-data folder, unchanged from the PC client's -- which
	// on this port is already a plain, visible directory laid out exactly like
	// Windows' Documents leaf (see SDL3Main.cpp and BuildUserDataPathFromRegistry).
	// So this needs no new location and invents no convention: the same relative
	// path under the folder that already holds Options.ini, save games and Maps.
	//
	// Presence is the switch. Without the file this does nothing and the port
	// behaves as before; with it, the INI checksum should land on the PC's value
	// -- and land on it honestly, because the simulation is then reading the same
	// unit data, which is the whole point of the checksum.
	{
		AsciiString userData = TheGlobalData->getPath_UserData();
		if (userData.isNotEmpty() && !userData.endsWith("/") && !userData.endsWith("\\"))
			userData.concat('/');

		AsciiString patchPath;
		AsciiString disableMarkerPath;
		AsciiString withModsMarkerPath;

		if (userData.isNotEmpty())
		{
			patchPath = userData;
			patchPath.concat("GeneralsOnlineGameData/500_900_CommunityPatch_CoreINI.big");

			disableMarkerPath = userData;
			disableMarkerPath.concat(kCommunityPatchDisableMarker);

			withModsMarkerPath = userData;
			withModsMarkerPath.concat(kCommunityPatchWithModsMarker);
		}

		// The PC client has a settings switch for this (DataPacks_UseCommunityPatch)
		// and a command-line override; a marker file is this port's equivalent, and
		// it sits beside the patch so turning the data off never means deleting it.
		const Bool disabled = disableMarkerPath.isNotEmpty()
			&& TheLocalFileSystem->doesFileExist(disableMarkerPath.str());

		// GeneralsX @bugfix Android port 27/09/2026 Not with a mod. The patch is the whole Zero
		// Hour INI set re-laid out as directories (Data\INI\CommandButton\*.ini, Object\...,
		// with CommandButton.ini itself emptied). A mod such as Contra 007 (!Contra007.big)
		// replaces the single-file originals and wins on the files both have, but not on the
		// patch's directory files, so both sets of definitions got loaded and the mod stopped
		// starting -- on 1.2.2, before the patch existed, it ran. The patch only exists to match
		// a PC lobby's INI checksum, which a modded install cannot match anyway. Mods name their
		// archives with a leading '!' so that they sort ahead of the retail ones (which all start
		// with a letter); -mod is the other way a mod is loaded.
		//
		// Only an archive that carries game data (Data\INI\...) counts: UI and texture add-ons
		// (HD control bars, texture packs) use the same '!' prefix, touch no INI, and must not
		// keep a player out of PC lobbies. The launcher applies the same rule to say which mod
		// it found (DataPackInstaller.findDataMod), and can set the player's override below.
		AsciiString modArchive;
		for (ArchiveFileMap::const_iterator it = m_archiveFileMap.begin(); it != m_archiveFileMap.end(); ++it)
		{
			const AsciiString base = getBaseFilename(it->first);
			if (gxIsDataModArchive(base, it->second))
			{
				modArchive = base;
				break;
			}
		}
		// GeneralsX @feature Android port 18/10/2026 The same rule for the mods turned on in the
		// launcher's Mods screen: one of their archives with game data keeps the patch out.
		for (size_t m = 0; m < m_managedModArchives.size() && modArchive.isEmpty(); ++m)
		{
			ArchiveFileMap::const_iterator managed = m_archiveFileMap.find(m_managedModArchives[m]);
			if (managed == m_archiveFileMap.end() || managed->second == nullptr)
				continue;
			FilenameList iniFiles;
			managed->second->getFileListInDirectory(AsciiString(""), AsciiString(""), AsciiString("*.ini"), iniFiles, TRUE);
			for (FilenameList::const_iterator f = iniFiles.begin(); f != iniFiles.end(); ++f)
			{
				if (f->startsWithNoCase("data\\ini\\") || f->startsWithNoCase("data/ini/"))
				{
					modArchive = getBaseFilename(m_managedModArchives[m]);
					break;
				}
			}
		}
		// GeneralsX @bugfix Android port 19/10/2026 A mod unpacked straight into the game folder
		// (issue #55: the reporter tried CWC's files loose too) is as much a mod as its archive.
		if (modArchive.isEmpty())
		{
			FilenameList looseFiles;
			TheLocalFileSystem->getFileListInDirectory(AsciiString::TheEmptyString, AsciiString("Data\\INI\\"),
				AsciiString("*.ini"), looseFiles, TRUE);
			for (FilenameList::const_iterator f = looseFiles.begin(); f != looseFiles.end(); ++f)
			{
				AsciiString lower = *f;
				lower.toLower();
				if (gxIsGameplayIni(lower))
				{
					modArchive = "loose files in Data\\INI";
					break;
				}
			}
		}
		if (modArchive.isEmpty() && TheGlobalData->m_modBIG.isNotEmpty())
			modArchive = TheGlobalData->m_modBIG;
		if (modArchive.isEmpty() && TheGlobalData->m_modDir.isNotEmpty())
			modArchive = TheGlobalData->m_modDir;

		// The player's override from the launcher ("use the patch with mods too"), for a mod
		// built on top of the GeneralsOnline patch: written beside the disable marker.
		const Bool withMods = withModsMarkerPath.isNotEmpty()
			&& TheLocalFileSystem->doesFileExist(withModsMarkerPath.str());
		if (modArchive.isNotEmpty() && withMods && !disabled)
		{
			fprintf(stderr, "[gxbig] mod %s installed, community patch mounted anyway (launcher "
				"switch)\n", modArchive.str());
			modArchive.clear();
		}

		if (disabled)
		{
			fprintf(stderr, "[gxbig] community patch disabled by %s; INI stays retail\n",
				disableMarkerPath.str());
		}
		else if (modArchive.isNotEmpty())
		{
			fprintf(stderr, "[gxbig] community patch not mounted: a mod is installed (%s), and the "
				"patch would mix its own INI files into the mod's\n", modArchive.str());
		}
		else if (patchPath.isNotEmpty() && TheLocalFileSystem->doesFileExist(patchPath.str()))
		{
			ArchiveFile* archiveFile = openArchiveFile(patchPath.str());
			if (archiveFile != nullptr)
			{
				loadIntoDirectoryTree(archiveFile, FALSE, TRUE);
				m_archiveFileMap[patchPath] = archiveFile;
				fprintf(stderr, "[gxbig] community patch mounted: %s\n", patchPath.str());
			}
			else
			{
				fprintf(stderr, "[gxbig] community patch found but could not be opened: %s\n", patchPath.str());
			}
		}
		else
		{
			fprintf(stderr, "[gxbig] no community patch archive at %s; INI stays retail\n",
				patchPath.isEmpty() ? "<no user data dir>" : patchPath.str());
		}
		fflush(stderr);
	}
#endif

	if (TheGlobalData->m_modBIG.isNotEmpty())
	{
		ArchiveFile *archiveFile = openArchiveFile(TheGlobalData->m_modBIG.str());

		if (archiveFile != nullptr) {
			DEBUG_LOG(("ArchiveFileSystem::loadMods - loading %s into the directory tree.", TheGlobalData->m_modBIG.str()));
			loadIntoDirectoryTree(archiveFile, TRUE);
			m_archiveFileMap[TheGlobalData->m_modBIG] = archiveFile;
			DEBUG_LOG(("ArchiveFileSystem::loadMods - %s inserted into the archive file map.", TheGlobalData->m_modBIG.str()));
		}
		else
		{
			DEBUG_LOG(("ArchiveFileSystem::loadMods - could not openArchiveFile(%s)", TheGlobalData->m_modBIG.str()));
		}
	}

	if (TheGlobalData->m_modDir.isNotEmpty())
	{
		MAYBE_UNUSED Bool ret = loadBigFilesFromDirectory(TheGlobalData->m_modDir, "*.big", TRUE);
		(void)ret;
		DEBUG_ASSERTLOG(ret, ("loadBigFilesFromDirectory(%s) returned FALSE!", TheGlobalData->m_modDir.str()));
	}

}

Bool ArchiveFileSystem::doesFileExist(const Char *filename, FileInstance instance) const
{
	return filename != nullptr && getArchiveFile(AsciiString(filename), instance) != nullptr;
}

ArchivedDirectoryInfo* ArchiveFileSystem::friend_getArchivedDirectoryInfo(const Char* directory)
{
	ArchivedDirectoryInfoResult result = getArchivedDirectoryInfo(directory);

	return result.dirInfo;
}

ArchiveFileSystem::ArchivedDirectoryInfoResult ArchiveFileSystem::getArchivedDirectoryInfo(const Char* directory, ArchivedDirectoryInfo* root)
{
	ArchivedDirectoryInfoResult result;
	ArchivedDirectoryInfo* dirInfo = root != nullptr ? root : &m_rootDirectory;

	AsciiString token;
	AsciiString tokenizer = directory;
	tokenizer.toLower();
	Bool infoInPath = tokenizer.nextToken(&token, "\\/");

	while (infoInPath && (!token.find('.') || tokenizer.find('.')))
	{
		ArchivedDirectoryInfoMap::iterator tempiter = dirInfo->m_directories.find(token);
		if (tempiter != dirInfo->m_directories.end())
		{
			dirInfo = &tempiter->second;
			infoInPath = tokenizer.nextToken(&token, "\\/");
		}
		else
		{
			// the directory doesn't exist
			result.dirInfo = nullptr;
			result.lastToken = AsciiString::TheEmptyString;
			return result;
		}
	}

	result.dirInfo = dirInfo;
	result.lastToken = token;
	return result;
}

File * ArchiveFileSystem::openFile(const Char *filename, Int access, FileInstance instance)
{
	ArchiveFile* archive = getArchiveFile(filename, instance);

	if (archive == nullptr)
		return nullptr;

	return archive->openFile(filename, access);
}

Bool ArchiveFileSystem::getFileInfo(const AsciiString& filename, FileInfo *fileInfo, FileInstance instance) const
{
	if (fileInfo == nullptr) {
		return FALSE;
	}

	if (filename.isEmpty()) {
		return FALSE;
	}

	ArchiveFile* archive = getArchiveFile(filename, instance);

	if (archive == nullptr)
		return FALSE;

	return archive->getFileInfo(filename, fileInfo);
}

ArchiveFile* ArchiveFileSystem::getArchiveFile(const AsciiString& filename, FileInstance instance) const
{
	ArchivedDirectoryInfo* root = nullptr;
	if (m_focus == FILE_FOCUS_RETAIL)
		root = const_cast<ArchivedDirectoryInfo*>(&m_retailRoot);
	else if (m_focus >= 0)
	{
		if (static_cast<size_t>(m_focus) >= m_managedModRoots.size())
			return nullptr;
		root = const_cast<ArchivedDirectoryInfo*>(&m_managedModRoots[static_cast<size_t>(m_focus)]);
	}
	ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename.str(), root);

	if (!result.valid())
		return nullptr;

	stl::const_range<ArchivedFileLocationMap> range = stl::get_range(result.dirInfo->m_files, result.lastToken, instance);

	if (!range.valid())
		return nullptr;
	
	return range.get()->second;
}

// Reforged-style source-local lookup. modFolder is the stable source identity
// used by the Android launcher; each folder owns an independent archive tree.
ArchiveFile* ArchiveFileSystem::getModArchiveFile(const AsciiString& filename, const AsciiString& modFolder, FileInstance instance) const
{
	if (filename.isEmpty() || modFolder.isEmpty())
		return nullptr;
	const std::vector<std::string>& folders = GXManagedMods::folders();
	for (size_t i = 0; i < folders.size() && i < m_managedModRoots.size(); ++i)
	{
		std::string requested(modFolder.str());
		std::string configured(folders[i]);
		for (size_t p = 0; p < requested.size(); ++p) if (requested[p] == '\\') requested[p] = '/';
		for (size_t p = 0; p < configured.size(); ++p) if (configured[p] == '\\') configured[p] = '/';
		while (!requested.empty() && requested[requested.size() - 1] == '/') requested.erase(requested.size() - 1);
		while (!configured.empty() && configured[configured.size() - 1] == '/') configured.erase(configured.size() - 1);
		if (requested.compare(0, configured.size(), configured) != 0 || requested.size() != configured.size())
			continue;
		ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename.str(), const_cast<ArchivedDirectoryInfo*>(&m_managedModRoots[i]));
		if (!result.valid())
			return nullptr;
		stl::const_range<ArchivedFileLocationMap> range = stl::get_range(result.dirInfo->m_files, result.lastToken, instance);
		return range.valid() ? range.get()->second : nullptr;
	}
	return nullptr;
}

File* ArchiveFileSystem::openModFile(const Char* filename, const AsciiString& modFolder, Int access, FileInstance instance)
{
	ArchiveFile* archive = getModArchiveFile(AsciiString(filename), modFolder, instance);
	return archive != nullptr ? archive->openFile(filename, access) : nullptr;
}

Bool ArchiveFileSystem::doesModFileExist(const Char* filename, const AsciiString& modFolder, FileInstance instance) const
{
	return getModArchiveFile(AsciiString(filename), modFolder, instance) != nullptr;
}

Bool ArchiveFileSystem::getModFileInfo(const AsciiString& filename, const AsciiString& modFolder, FileInfo* fileInfo, FileInstance instance) const
{
	if (fileInfo == nullptr)
		return FALSE;
	memset(fileInfo, 0, sizeof(*fileInfo));
	ArchiveFile* archive = getModArchiveFile(filename, modFolder, instance);
	return archive != nullptr && archive->getFileInfo(filename, fileInfo);
}

// Resolve the duplicate-file slot for one exact archive. FileInstance is a
// per-path index in the archive priority list, not a global archive number.
Bool ArchiveFileSystem::getFileInstanceForArchive(const AsciiString& filename, const AsciiString& archiveFilename, FileInstance *instance) const
{
	if (instance == nullptr || filename.isEmpty() || archiveFilename.isEmpty())
		return FALSE;

	ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename.str());
	if (!result.valid())
		return FALSE;

	stl::const_range<ArchivedFileLocationMap> range = stl::get_range(result.dirInfo->m_files, result.lastToken, 0);
	if (!range.valid())
		return FALSE;

	FileInstance index = 0;
	for (ArchivedFileLocationMap::const_iterator it = range.begin; it != range.end; ++it, ++index)
	{
		if (it->second != nullptr)
		{
			// Callers may identify an archive by its display name (legacy) or by
			// the absolute path written by the Android mod launcher. Prefer the
			// exact path when supplied; keep the name comparison for older callers.
			const AsciiString archiveName = it->second->getName();
			const AsciiString archivePath = it->second->getPath();
			if (archiveName.compareNoCase(archiveFilename) == 0
				|| archivePath.compareNoCase(archiveFilename) == 0)
			{
				*instance = index;
				return TRUE;
			}
		}
		if (index == ~FileInstance(0))
			return FALSE;
	}

	return FALSE;
}

// Resolve the highest-priority matching file from any archive inside one selected mod folder.
// The per-file instance is local to this virtual path, so archive ordering for other paths is irrelevant.
Bool ArchiveFileSystem::getFileInstanceForMod(const AsciiString& filename, const AsciiString& modFolder, FileInstance *instance) const
{
	if (instance == nullptr || filename.isEmpty() || modFolder.isEmpty())
		return FALSE;

	// Mod source IDs may originate from Android paths while archive paths can
	// retain separators from the archive registration layer. Normalize both
	// before the folder-boundary comparison so a valid archive is not skipped
	// solely because one path uses '\\' and the other uses '/'.
	std::string folder(modFolder.str());
	if (folder.empty())
		return FALSE;
	for (size_t i = 0; i < folder.size(); ++i)
	{
		if (folder[i] == '\\')
			folder[i] = '/';
	}
	while (folder.size() > 1 && folder[folder.size() - 1] == '/')
		folder.erase(folder.size() - 1);
	if (folder[folder.size() - 1] != '/')
		folder += '/';

	ArchivedDirectoryInfoResult result = const_cast<ArchiveFileSystem*>(this)->getArchivedDirectoryInfo(filename.str());
	if (!result.valid())
		return FALSE;

	stl::const_range<ArchivedFileLocationMap> range = stl::get_range(result.dirInfo->m_files, result.lastToken, 0);
	if (!range.valid())
		return FALSE;

	FileInstance index = 0;
	for (ArchivedFileLocationMap::const_iterator it = range.begin; it != range.end; ++it, ++index)
	{
		if (it->second != nullptr)
		{
			const AsciiString archivePath = it->second->getPath();
			std::string normalizedArchivePathText(archivePath.str());
			for (size_t pathChar = 0; pathChar < normalizedArchivePathText.size(); ++pathChar)
			{
				if (normalizedArchivePathText[pathChar] == '\\')
					normalizedArchivePathText[pathChar] = '/';
			}
			const AsciiString normalizedArchivePath(normalizedArchivePathText.c_str());
			if (normalizedArchivePath.startsWithNoCase(folder.c_str()))
			{
				*instance = index;
				return TRUE;
			}
		}
		if (index == ~FileInstance(0))
			return FALSE;
	}
	return FALSE;
}

void ArchiveFileSystem::getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	if (m_focus >= 0)
	{
		const std::vector<std::string>& folders = GXManagedMods::folders();
		if (static_cast<size_t>(m_focus) < folders.size())
			getFileListInDirectoryForMod(AsciiString(folders[static_cast<size_t>(m_focus)].c_str()), originalDirectory, searchName, filenameList, searchSubdirectories);
		return;
	}
	if (m_focus == FILE_FOCUS_RETAIL)
	{
		for (std::vector<AsciiString>::const_iterator it = m_retailArchives.begin(); it != m_retailArchives.end(); ++it)
		{
			ArchiveFileMap::const_iterator archive = m_archiveFileMap.find(*it);
			if (archive != m_archiveFileMap.end() && archive->second != nullptr)
				archive->second->getFileListInDirectory(currentDirectory, originalDirectory, searchName, filenameList, searchSubdirectories);
		}
		return;
	}
	for (ArchiveFileMap::const_iterator it = m_archiveFileMap.begin(); it != m_archiveFileMap.end(); ++it)
		if (it->second != nullptr)
			it->second->getFileListInDirectory(currentDirectory, originalDirectory, searchName, filenameList, searchSubdirectories);
}

// Enumerate files from one managed mod only. Archives are visited from highest
// to lowest priority so a lower-priority archive cannot add a duplicate path
// already supplied by a higher-priority archive in the same mod.
void ArchiveFileSystem::getFileListInDirectoryForMod(const AsciiString& modFolder, const AsciiString& directory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const
{
	if (modFolder.isEmpty())
		return;

	std::string folder(modFolder.str());
	for (size_t i = 0; i < folder.size(); ++i)
	{
		if (folder[i] == '\\')
			folder[i] = '/';
	}
	while (folder.size() > 1 && folder[folder.size() - 1] == '/')
		folder.erase(folder.size() - 1);
	folder += '/';

	FilenameList seenFiles;
	for (std::vector<AsciiString>::const_reverse_iterator it = m_managedModArchives.rbegin(); it != m_managedModArchives.rend(); ++it)
	{
		ArchiveFileMap::const_iterator archiveIt = m_archiveFileMap.find(*it);
		if (archiveIt == m_archiveFileMap.end() || archiveIt->second == nullptr)
			continue;

		AsciiString archivePath = archiveIt->second->getPath();
		std::string normalizedArchivePath(archivePath.str());
		for (size_t i = 0; i < normalizedArchivePath.size(); ++i)
		{
			if (normalizedArchivePath[i] == '\\')
				normalizedArchivePath[i] = '/';
		}
		if (normalizedArchivePath.size() < folder.size() ||
			AsciiString(normalizedArchivePath.c_str()).startsWithNoCase(folder.c_str()) == FALSE)
			continue;

		FilenameList archiveFiles;
		archiveIt->second->getFileListInDirectory(AsciiString(""), directory, searchName, archiveFiles, searchSubdirectories);
		for (FilenameList::const_iterator fileIt = archiveFiles.begin(); fileIt != archiveFiles.end(); ++fileIt)
		{
			Bool alreadySeen = FALSE;
			for (FilenameList::const_iterator seenIt = seenFiles.begin(); seenIt != seenFiles.end(); ++seenIt)
			{
				if (seenIt->compareNoCase(*fileIt) == 0)
				{
					alreadySeen = TRUE;
					break;
				}
			}
			if (!alreadySeen)
			{
				seenFiles.push_back(*fileIt);
				filenameList.push_back(*fileIt);
			}
		}
	}
}
