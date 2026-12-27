// Emacs style mode select   -*- C++ -*- 
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This source is available for distribution and/or modification
// only under the terms of the DOOM Source Code License as
// published by id Software. All rights reserved.
//
// The source is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License
// for more details.
//
// $Log:$
//
// DESCRIPTION:
//	Handles WAD file header, directory, lump I/O.
//
//-----------------------------------------------------------------------------


static const char
rcsid[] = "$Id: w_wad.c,v 1.5 1997/02/03 16:47:57 b1 Exp $";


#ifdef NORMALUNIX
#include <ctype.h>
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include <malloc.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <alloca.h>
#include <errno.h>
#include <mint/osbind.h>
#define O_BINARY		0
#endif

//
// GEMDOS-backed file I/O.
//
// MiNTLib's open()/read()/lseek() do not work against ACSI2STM GemDrive
// (open() returns ENOENT/ENOTDIR for files that GEMDOS Fopen() opens fine),
// so all WAD I/O goes straight through the GEMDOS traps instead. These
// shadow the libc names used below; handles are GEMDOS handles (long).
//
#define O_RDONLY_GEMDOS		0

static int W_Open (const char *name)
{
    long h = Fopen ((char *)name, O_RDONLY_GEMDOS);
    return (h < 0) ? -1 : (int)h;
}

static void W_Close (int handle)
{
    Fclose ((short)handle);
}

static int W_Read (int handle, void *buf, int len)
{
    long n = Fread ((short)handle, (long)len, buf);
    return (n < 0) ? -1 : (int)n;
}

static int W_Seek (int handle, int offset, int whence)
{
    return (int)Fseek ((long)offset, (short)handle, (short)whence);
}

static int W_FileLength (int handle)
{
    long len = Fseek (0, (short)handle, 2);	// seek to end
    Fseek (0, (short)handle, 0);		// rewind
    return (int)len;
}

#define open(name,flags)	W_Open(name)
#define close(h)		W_Close(h)
#define read(h,buf,len)		W_Read((h),(buf),(len))
#define lseek(h,off,whence)	W_Seek((h),(off),(whence))

#include "doomtype.h"
#include "m_swap.h"
#include "i_system.h"
#include "z_zone.h"

#ifdef __GNUG__
#pragma implementation "w_wad.h"
#endif
#include "w_wad.h"






//
// GLOBALS
//

// A lump's handle when its file is held in memory (W_HoldFiles): its position
// is then its address
#define HELD_HANDLE	-2

// Location of each lump on disk.
lumpinfo_t*		lumpinfo;		
int			numlumps;

void**			lumpcache;


#define strcmpi	strcasecmp
/*
void strupr (char* s)
{
    while (*s) { *s = toupper(*s); s++; }
}
*/
int filelength (int handle)
{
    // handle is a GEMDOS handle (see W_Open); use the GEMDOS-backed helper
    // rather than fstat(), which doesn't understand these handles.
    return W_FileLength (handle);
}


void
ExtractFileBase
( char*		path,
  char*		dest )
{
    char*	src;
    int		length;

    src = path + strlen(path) - 1;
    
    // back up until a \ or the start
    while (src != path
	   && *(src-1) != '\\'
	   && *(src-1) != '/')
    {
	src--;
    }
    
    // copy up to eight characters
    memset (dest,0,8);
    length = 0;
    
    while (*src && *src != '.')
    {
	if (++length == 9)
	    I_Error ("Filename base of %s >8 chars",path);

	*dest++ = toupper((int)*src++);
    }
}





//
// LUMP BASED ROUTINES.
//

//
// W_AddFile
// All files are optional, but at least one file must be
//  found (PWAD, if all required lumps are present).
// Files with a .wad extension are wadlink files
//  with multiple lumps.
// Other files are single lumps with the base filename
//  for the lump name.
//
// If filename starts with a tilde, the file is handled
//  specially to allow map reloads.
// But: the reload feature is a fragile hack...

int			reloadlump;
char*			reloadname;


void W_AddFile (char *filename)
{
    wadinfo_t		header;
    lumpinfo_t*		lump_p;
    unsigned		i;
    int			handle;
    int			length;
    int			startlump;
    filelump_t*		fileinfo;
    filelump_t		singleinfo;
    int			storehandle;
    
    // open the file and add to directory

    // handle reload indicator.
    if (filename[0] == '~')
    {
	filename++;
	reloadname = filename;
	reloadlump = numlumps;
    }
		
    if ( (handle = open (filename,O_RDONLY | O_BINARY)) == -1)
    {
	printf (" couldn't open %s\n",filename);
	return;
    }

    printf (" adding %s\n",filename);
    startlump = numlumps;
	
    if (strcmpi (filename+strlen(filename)-3 , "wad" ) )
    {
	// single lump file
	fileinfo = &singleinfo;
	singleinfo.filepos = 0;
	singleinfo.size = LONG(filelength(handle));
	ExtractFileBase (filename, singleinfo.name);
	numlumps++;
    }
    else 
    {
	// WAD file
	read (handle, &header, sizeof(header));
	if (strncmp(header.identification,"IWAD",4))
	{
	    // Homebrew levels?
	    if (strncmp(header.identification,"PWAD",4))
	    {
		I_Error ("Wad file %s doesn't have IWAD "
			 "or PWAD id\n", filename);
	    }
	    
	    // ???modifiedgame = true;		
	}
	header.numlumps = LONG(header.numlumps);
	header.infotableofs = LONG(header.infotableofs);
	length = header.numlumps*sizeof(filelump_t);
	fileinfo = alloca (length);
	lseek (handle, header.infotableofs, SEEK_SET);
	read (handle, fileinfo, length);
	numlumps += header.numlumps;
    }

    // Fill in lumpinfo
    lumpinfo = realloc (lumpinfo, numlumps*sizeof(lumpinfo_t));
    printf("lumps: %d, size: %d, lumpinfo: %p \n", numlumps, numlumps*sizeof(lumpinfo_t), lumpinfo);


    if (!lumpinfo)
	I_Error ("Couldn't realloc lumpinfo");

    lump_p = &lumpinfo[startlump];
	
    storehandle = reloadname ? -1 : handle;
	
    for (i=startlump ; i<numlumps ; i++,lump_p++, fileinfo++)
    {
	lump_p->handle = storehandle;
	lump_p->position = LONG(fileinfo->filepos);
	lump_p->size = LONG(fileinfo->size);
	strncpy (lump_p->name, fileinfo->name, 8);
    }
	
    if (reloadname)
	close (handle);
}




//
// W_Reload
// Flushes any of the reloadable lumps in memory
//  and reloads the directory.
//
void W_Reload (void)
{
    wadinfo_t		header;
    int			lumpcount;
    lumpinfo_t*		lump_p;
    unsigned		i;
    int			handle;
    int			length;
    filelump_t*		fileinfo;
	
    if (!reloadname)
	return;
		
    if ( (handle = open (reloadname,O_RDONLY | O_BINARY)) == -1)
	I_Error ("W_Reload: couldn't open %s",reloadname);

    read (handle, &header, sizeof(header));
    lumpcount = LONG(header.numlumps);
    header.infotableofs = LONG(header.infotableofs);
    length = lumpcount*sizeof(filelump_t);
    fileinfo = alloca (length);
    lseek (handle, header.infotableofs, SEEK_SET);
    read (handle, fileinfo, length);
    
    // Fill in lumpinfo
    lump_p = &lumpinfo[reloadlump];
	
    for (i=reloadlump ;
	 i<reloadlump+lumpcount ;
	 i++,lump_p++, fileinfo++)
    {
	if (lumpcache[i])
	    Z_Free (lumpcache[i]);

	lump_p->position = LONG(fileinfo->filepos);
	lump_p->size = LONG(fileinfo->size);
    }
	
    close (handle);
}



void W_MakeName (int name8[2], const char* name)
{
    char*	s = (char *)name8;
    int		i;

    // (a level looks up a few thousand: toupper is a call a letter)
    name8[0] = name8[1] = 0;
    for (i=0 ; i<8 && name[i] ; i++)
	s[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - 32 : name[i];
}

int W_NameHash (const int name8[2])
{
    unsigned	h = name8[0] ^ (name8[1] << 3);

    h += h >> 16;
    h ^= h >> 5;
    return (h ^ (h >> 8)) & (NAMEHASH-1);
}

// Lumps by their names, for W_CheckNumForName: the last lump first, as a
// later file's lump comes before an earlier one's
static short		lumphash[NAMEHASH];	// -1 for none
static short*		lumphashnext;

static void W_InitHash (void)
{
    int		h;
    int		i;

    lumphashnext = malloc (numlumps * sizeof(*lumphashnext));
    if (!lumphashnext)
	I_Error ("Couldn't allocate lumphashnext");
    memset (lumphash, -1, sizeof(lumphash));
    for (i=0 ; i<numlumps ; i++)
    {
	h = W_NameHash ((const int *)lumpinfo[i].name);
	lumphashnext[i] = lumphash[h];
	lumphash[h] = i;
    }
}


//
// W_FilesLength
// The files' length together, for I_ZoneBase to leave room for them:
//  0 with a file to reload, which is read again each time.
//
int W_FilesLength (char** filenames)
{
    int		length = 0;
    int		handle;

    for ( ; *filenames ; filenames++)
    {
	if (**filenames == '~')
	    return 0;
	if ( (handle = open (*filenames,O_RDONLY | O_BINARY)) == -1)
	    continue;
	length += filelength (handle);
	close (handle);
    }
    return length;
}


//
// W_HoldFiles
// Reads each file into memory whole, where there is room for all of them
//  beside the zone (I_AllocWad): its lumps then come from there. A lump from
//  a hard disk costs a seek and a read, about 22 ms on a TT with ACSI2STM,
//  and Doom reads 860 of them to its first level with the shareware WAD
//  (1,340 with the registered one), and more in play as things come into
//  view.
//
static void W_HoldFiles (void)
{
    int		first;
    int		end;
    int		i;
    int		handle;
    int		length;
    byte*	image;

    for (first = 0 ; first < numlumps ; first = end)
    {
	handle = lumpinfo[first].handle;
	length = filelength (handle);
	image = I_AllocWad (length);
	for (end = first ; end < numlumps && lumpinfo[end].handle == handle ; end++)
	{
	    // a lump that isn't all in the file: W_ReadLump's error, not this
	    if (lumpinfo[end].size
		&& (unsigned)lumpinfo[end].position + lumpinfo[end].size > length)
		image = NULL;
	}
	if (!image || read (handle, image, length) != length)
	    continue;
	for (i = first ; i < end ; i++)
	{
	    lumpinfo[i].handle = HELD_HANDLE;
	    lumpinfo[i].position += (int)image;
	}
	close (handle);
	printf (" %d bytes held in memory\n", length);
    }
}



//
// W_InitMultipleFiles
// Pass a null terminated list of files to use.
// All files are optional, but at least one file
//  must be found.
// Files with a .wad extension are idlink files
//  with multiple lumps.
// Other files are single lumps with the base filename
//  for the lump name.
// Lump names can appear multiple times.
// The name searcher looks backwards, so a later file
//  does override all earlier ones.
//
void W_InitMultipleFiles (char** filenames)
{	
    int		size;
    
    // open all the files, load headers, and count lumps
    numlumps = 0;

    // will be realloced as lumps are added
    lumpinfo = malloc(1);	

    for ( ; *filenames ; filenames++)
	W_AddFile (*filenames);

    if (!numlumps)
	I_Error ("W_InitFiles: no files found");
    
    // set up caching
    size = numlumps * sizeof(*lumpcache);
    lumpcache = malloc (size);
    
    if (!lumpcache)
	I_Error ("Couldn't allocate lumpcache");

    memset (lumpcache,0, size);
    W_InitHash ();
    W_HoldFiles ();
}




//
// W_InitFile
// Just initialize from a single file.
//
void W_InitFile (char* filename)
{
    char*	names[2];

    names[0] = filename;
    names[1] = NULL;
    W_InitMultipleFiles (names);
}



//
// W_NumLumps
//
int W_NumLumps (void)
{
    return numlumps;
}



//
// W_CheckNumForName
// Returns -1 if name not found.
//

int W_CheckNumForName (char* name)
{
    int		name8[2];
    int		i;
    lumpinfo_t*	lump_p;

    W_MakeName (name8, name);

    // the last first, so patch lump files take precedence
    for (i=lumphash[W_NameHash (name8)] ; i>=0 ; i=lumphashnext[i])
    {
	lump_p = &lumpinfo[i];
	if ( *(int *)lump_p->name == name8[0]
	     && *(int *)&lump_p->name[4] == name8[1])
	{
	    return i;
	}
    }

    // TFB. Not found.
    return -1;
}




//
// W_GetNumForName
// Calls W_CheckNumForName, but bombs out if not found.
//
int W_GetNumForName (char* name)
{
    int	i;

    i = W_CheckNumForName (name);
    
    if (i == -1)
      I_Error ("W_GetNumForName: %s not found!", name);
      
    return i;
}


//
// W_LumpLength
// Returns the buffer size needed to load the given lump.
//
int W_LumpLength (int lump)
{
    if (lump >= numlumps)
	I_Error ("W_LumpLength: %i >= numlumps",lump);

    return lumpinfo[lump].size;
}



//
// W_ReadLump
// Loads the lump into the given buffer,
//  which must be >= W_LumpLength().
//
void
W_ReadLump
( int		lump,
  void*		dest )
{
    int		c;
    lumpinfo_t*	l;
    int		handle;
	
    if (lump >= numlumps)
	I_Error ("W_ReadLump: %i >= numlumps",lump);

    l = lumpinfo+lump;
	
    if (l->handle == HELD_HANDLE)
    {
	memcpy (dest, (void *)l->position, l->size);
	return;
    }

    // ??? I_BeginRead ();
	
    if (l->handle == -1)
    {
	// reloadable file, so use open / read / close
	if ( (handle = open (reloadname,O_RDONLY | O_BINARY)) == -1)
	    I_Error ("W_ReadLump: couldn't open %s",reloadname);
    }
    else
	handle = l->handle;
		
    lseek (handle, l->position, SEEK_SET);
    c = read (handle, dest, l->size);

    if (c < l->size)
	I_Error ("W_ReadLump: only read %i of %i on lump %i",
		 c,l->size,lump);	

    if (l->handle == -1)
	close (handle);
		
    // ??? I_EndRead ();
}




//
// W_CacheLumpNum
//
void*
W_CacheLumpNum
( int		lump,
  int		tag )
{
    byte*	ptr;

    if ((unsigned)lump >= numlumps)
	I_Error ("W_CacheLumpNum: %i >= numlumps",lump);
		
    if (!lumpcache[lump])
    {
	// read the lump in
	
	//printf ("cache miss on lump %i\n",lump);
	ptr = Z_Malloc (W_LumpLength (lump), tag, &lumpcache[lump]);
	W_ReadLump (lump, lumpcache[lump]);
    }
    else
    {
	//printf ("cache hit on lump %i\n",lump);
	Z_ChangeTag (lumpcache[lump],tag);
    }
	
    return lumpcache[lump];
}



//
// W_LumpToRead
// A lump to read something from now: where it is, if its file is held in
//  memory, so that it takes no room in the zone. But not at an odd address,
//  where a 68000 can't read a word.
//
const void* W_LumpToRead (int lump)
{
    const lumpinfo_t*	l = lumpinfo + lump;

    if (l->handle == HELD_HANDLE && !(l->position & 1))
	return (const void *)l->position;
    return W_CacheLumpNum (lump, PU_CACHE);
}



//
// W_CacheLumpName
//
void*
W_CacheLumpName
( char*		name,
  int		tag )
{
    return W_CacheLumpNum (W_GetNumForName(name), tag);
}
