/*
 * Copyright (C) 2002 - David W. Durham
 *
 * This file is part of ReZound, an audio editing application, but
 * could be used for other applications which could use the PoolFile
 * class's functionality.
 *
 * PoolFile is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * PoolFile is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef __CFile_H__
#define __CFile_H__

#include "../../config/common.h"

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <sys/types.h> // for off_t and ssize_t

/*
 * The file I/O class that TPoolFile uses to read and write to disk.
 *
 * Addresses passed to it are offsets in the file's data, which starts after a 512 byte header.
 * The header is the one written by the former CMultiFile class, which split files larger than
 * 2GB into several files ("name", "name.1", "name.2", ...) tied together by the header.  CFile
 * always uses a single file (64 bit file offsets make the splitting unnecessary) and writes the
 * same header with a file count of 1, so files written by either class can be opened by the
 * other, as long as they were not split.  Opening a split file throws an exception.
 *
 * Reads and writes use pread()/pwrite(), so they don't depend on a shared file position and
 * concurrent reads at different positions are safe.
 */
class CFile
{
public:
	typedef uint64_t l_addr_t;	// address within the file's data (note, this is NOT the l_addr_t given to TPoolFile, it's actually TPoolFile's p_addr_t)

	CFile();
	virtual ~CFile();

	// opens the file, creating it if canCreate is true and it doesn't exist
	void open(const string filename,const bool canCreate);
	bool isOpen() const { return fd>=0; }
	void close(bool removeFile=false);
	void rename(const string newFilename);

	// The seek, tell, read and write methods that take an RHandle advance its position
	class RHandle
	{
	public:
		RHandle() { position=0; }
	private:
		friend class CFile;
		CFile::l_addr_t position;
	};

	void seek(const l_addr_t position,RHandle &handle) const;
	const l_addr_t tell(RHandle &handle) const;

	void read(void *buffer,const l_addr_t count,RHandle &handle) const;
	void read(void *buffer,const l_addr_t count,const l_addr_t position) const;

	// writing past the end grows the file
	void write(const void *buffer,const l_addr_t count,RHandle &handle);
	void write(const void *buffer,const l_addr_t count,const l_addr_t position);

	void setSize(const l_addr_t newSize);
	void sync() const;

	const l_addr_t getActualSize() const;	// size of the file on disk, including the header
	const l_addr_t getSize() const;		// size of the file's data

PRIVATE:

	int fd;
	string filename;
	uint32_t matchSignature;	// identifies the file in its header (formerly tied a set of split files together)
	l_addr_t size;			// size of the file's data, not including the header

	void readHeader();
	void writeHeader();
	void setFileSize(const off_t newFileSize);
};

#endif
