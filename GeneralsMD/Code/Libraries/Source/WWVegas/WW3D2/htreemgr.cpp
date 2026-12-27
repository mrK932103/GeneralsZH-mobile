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

/* $Header: /Commando/Code/ww3d2/htreemgr.cpp 2     9/19/01 6:17p Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/htreemgr.cpp                           $*
 *                                                                                             *
 *                       Author:: Byon_g                                                       *
 *                                                                                             *
 *                     $Modtime:: 9/14/01 12:01p                                              $*
 *                                                                                             *
 *                    $Revision:: 2                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   HTreeManagerClass::HTreeManagerClass -- constructor                                       *
 *   HTreeManagerClass::~HTreeManagerClass -- destructor                                       *
 *   HTreeManagerClass::Free -- de-allocate all memory in use                                  *
 *   HTreeManagerClass::Free_All_Trees -- de-allocates all hierarchy trees currently loaded    *
 *   HTreeManagerClass::Load_Tree -- load a hierarchy tree from a file                         *
 *   HTreeManagerClass::Get_Tree_ID -- look up the ID of a named hierarchy tree                *
 *   HTreeManagerClass::Get_Tree -- get a pointer to the specified hierarchy tree              *
 *   HTreeManagerClass::Get_Tree -- get a pointer to the specified hierarchy tree              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "htreemgr.h"
#include "ffactory.h"
#include "htree.h"
#include "chunkio.h"
#include "wwmemlog.h"
#include "w3dexclusionlist.h"


/***********************************************************************************************
 * HTreeManagerClass::HTreeManagerClass -- constructor                                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
HTreeManagerClass::HTreeManagerClass() :
	NumTrees(0)
{
	for (int treeidx=0; treeidx < MAX_TREES; treeidx++) {
		TreePtr[treeidx] = nullptr;
	}
}

/***********************************************************************************************
 * HTreeManagerClass::~HTreeManagerClass -- destructor                                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
HTreeManagerClass::~HTreeManagerClass()
{
	Free();
}

/***********************************************************************************************
 * HTreeManagerClass::Free -- de-allocate all memory in use                                    *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
void HTreeManagerClass::Free()
{
	Free_All_Trees();
}

/***********************************************************************************************
 * HTreeManagerClass::Free_All_Trees -- de-allocates all hierarchy trees currently loaded      *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
void HTreeManagerClass::Free_All_Trees()
{
	// Clear the hash table
	TreeHash.Remove_All();

	for (int treeidx=0; treeidx < MAX_TREES; treeidx++) {
		delete TreePtr[treeidx];
		TreePtr[treeidx] = nullptr;
	}
	NumTrees = 0;
}

/***********************************************************************************************
 * HTreeManagerClass::Free_All_Trees_With_Exclusion_List -- de-allocates all trees not in list *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/12/2002 GH  : Created.                                                                 *
 *=============================================================================================*/
void HTreeManagerClass::Free_All_Trees_With_Exclusion_List(const W3DExclusionListClass & exclusion_list)
{
	// For this system, since it is so simplistic, we simply loop over the array either deleting the tree
	// or copying it to the new tail index if it is excluded.
	int new_tail = 0;

	int treeidx=0;
	for (; treeidx < MAX_TREES; treeidx++) {
		if (TreePtr[treeidx] != nullptr) {

			if (exclusion_list.Is_Excluded(TreePtr[treeidx])) {

				//WWDEBUG_SAY(("excluding tree %s",TreePtr[treeidx]->Get_Name()));
				if (new_tail != treeidx)
				{
					TreePtr[new_tail] = TreePtr[treeidx];
					TreePtr[treeidx] = nullptr;
				}
				new_tail++;

			} else {

				//WWDEBUG_SAY(("deleting tree %s",TreePtr[treeidx]->Get_Name()));
				delete TreePtr[treeidx];
				TreePtr[treeidx] = nullptr;
			}
		}
	}
	NumTrees = new_tail;

	// Clear the hash table
	TreeHash.Remove_All();

	// Add back any trees that were not deleted
	for (treeidx=0; treeidx < new_tail; treeidx++)
	{
		// Insert to hash table for fast name based search
		StringClass lower_case_name(TreePtr[treeidx]->Get_Name(),true);
		_strlwr(lower_case_name.Peek_Buffer());
		TreeHash.Insert(TreePtr[treeidx]->Get_Cache_Key(), TreePtr[treeidx]);
	}
}

/***********************************************************************************************
 * HTreeManagerClass::Load_Tree -- load a hierarchy tree from a file                           *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
int HTreeManagerClass::Load_Tree(ChunkLoadClass & cload)
{
	WWMEMLOG(MEM_ANIMATION);
	HTreeClass * newtree = W3DNEW HTreeClass;

	if (newtree == nullptr) {
		goto Error;
	}

	if (newtree->Load_W3D(cload) != HTreeClass::OK) {

		// load failed, delete and return error
		delete newtree;
		goto Error;

	} else {

		const StringClass& sourceId = FileFactoryClass::GetCurrentSource();
		newtree->Set_Source_Id(sourceId.str());
		StringClass lower_case_name(newtree->Get_Name(), true);
		_strlwr(lower_case_name.Peek_Buffer());
		StringClass cacheKey(lower_case_name);
		if (!sourceId.Is_Empty())
		{
			cacheKey = sourceId;
			cacheKey += "::";
			cacheKey += lower_case_name;
		}
		newtree->Set_Cache_Key(cacheKey);

		// Keep the fixed-size manager bounded when loading many mod assets.
		if (NumTrees >= MAX_TREES || Get_Tree_ID(newtree->Get_Name()) != -1)
		{
			delete newtree;
			goto Error;
		}

		TreePtr[NumTrees] = newtree;
		NumTrees++;
		TreeHash.Insert(cacheKey, newtree);
	}

	return 0;

Error:

	return 1;

}

/***********************************************************************************************
 * HTreeManagerClass::Get_Tree_ID -- look up the ID of a named hierarchy tree                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
int HTreeManagerClass::Get_Tree_ID(const char * name)
{
	const StringClass& sourceId = FileFactoryClass::GetCurrentSource();
	for (int i=0; i<NumTrees; i++) {
		if (TreePtr[i] && TreePtr[i]->Get_Source_Id() == sourceId
			&& stricmp(name, TreePtr[i]->Get_Name()) == 0) {
			return i;
		}
	}
	return -1;
}

/***********************************************************************************************
 * HTreeManagerClass::Get_Tree_Name -- look up the name of a id'd hierarchy tree                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
char *HTreeManagerClass::Get_Tree_Name(const int idx)
{
	if ((idx < NumTrees) && TreePtr[idx]) {
		if (TreePtr[idx]) {
			return (char *)TreePtr[idx]->Get_Name();
		}
	}

	return nullptr;
}



/***********************************************************************************************
 * HTreeManagerClass::Get_Tree -- get a pointer to the specified hierarchy tree                *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
HTreeClass * HTreeManagerClass::Get_Tree(const char * name)
{
	StringClass lowerCaseName(name, true);
	_strlwr(lowerCaseName.Peek_Buffer());
	const StringClass& sourceId = FileFactoryClass::GetCurrentSource();
	StringClass cacheKey(lowerCaseName);
	if (!sourceId.Is_Empty())
	{
		cacheKey = sourceId;
		cacheKey += "::";
		cacheKey += lowerCaseName;
	}
	// A source-owned hierarchy wins, but shared base-game hierarchies remain valid
	// dependencies when the selected mod does not provide its own copy. The
	// unqualified key is reserved for base-game entries; sibling mods use their
	// own source-qualified keys and can never be selected by this fallback.
	HTreeClass *tree = TreeHash.Get(cacheKey);
	if (tree == nullptr && !sourceId.Is_Empty())
		tree = TreeHash.Get(lowerCaseName);
	return tree;
}


/***********************************************************************************************
 * HTreeManagerClass::Get_Tree -- get a pointer to the specified hierarchy tree                *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1997 GH  : Created.                                                                 *
 *=============================================================================================*/
HTreeClass * HTreeManagerClass::Get_Tree(int id)
{
	if ((id >= 0) && (id < NumTrees)) {
		return TreePtr[id];
	} else {
		return nullptr;
	}
}
