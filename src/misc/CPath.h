/* 
 * Copyright (C) 2002 - David W. Durham
 * 
 * This file is part of ReZound, an audio editing application.
 * 
 * ReZound is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 * 
 * ReZound is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef CCXX_path_H_
#define CCXX_path_H_

#include "../../config/common.h"

#include <fcntl.h>
#include <libgen.h> // for basename and dirname
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

/*
 * Information about a path name, gathered when it's constructed or set.
 */
class CPath
{
public:
	static constexpr char dirDelim='/';

	CPath(const string &_path="")
	{
		setPath(_path);
	}

	virtual ~CPath()=default;

	/*
		changes the path from what it was constructed with
	*/
	void setPath(const string &_path)
	{
		namespace fs=std::filesystem;

		path=_path;
		std::error_code ec;
		status=fs::status(path,ec);
		if(ec)
		{
			_exists=false;
			_permDenied= (ec==std::errc::permission_denied);
			if(!_permDenied && ec!=std::errc::no_such_file_or_directory)
				throw runtime_error(string(__func__)+" -- error stat-ing path name -- '"+path+"' -- "+ec.message());
		}
		else
		{
			_exists=fs::exists(status);
			_permDenied=false;
		}
	}

	/*
		returns the path constructed with or the last one passed to setPath
	*/
	const char *getPath() const
	{
		return path.c_str();
	}

	/*
		returns true iff the pathname exists and we could access it
		hence, permission denied makes this returned false even if it did exist :-/
	*/
	bool exists() const
	{
		return _exists;
	}

	/*
		returns true if the maybe some of the pathname exists but we couldn't access it
	*/
	bool permDenied() const
	{
		return _permDenied;
	}

	/*
		possbily creates the path and/or updates its time(s) to current
	*/
	bool touch(bool canCreate=true,bool throwIfError=true) const
	{
		const int fd=open(path.c_str(),O_WRONLY | O_NONBLOCK | O_NOCTTY | (canCreate ? O_CREAT : 0),S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
		if(fd==-1)
		{
			if(!canCreate && errno==ENOENT)
				return true;
			if(throwIfError)
				throw runtime_error(string(__func__)+" -- error touching path name '"+path+"' -- "+strerror(errno));
			return false;
		}
		close(fd);
		return true;
	}

	/*
		returns the absolute path resolved from a possibly relative path
	*/
	const string realPath() const
	{
		if(!_exists)
			return "";
		std::error_code ec;
		const std::filesystem::path p=std::filesystem::canonical(path,ec);
		return ec ? string() : p.string();
	}

	/*
		returns the extension of the path name (i.e. returns "ext" for "/dir1/dir2/file.ext")
	*/
	const string extension() const
	{
		// the right-most '.' which is also after the right-most dirDelim
		const size_t lastDot=path.rfind('.');
		if(lastDot==string::npos)
			return "";
		const size_t lastDirDelim=path.rfind(dirDelim);
		if(lastDirDelim==string::npos || lastDot>lastDirDelim)
			return path.substr(lastDot+1);
		return "";
	}

	/*
		returns just the directory name(s) part of the path (i.e. returns "/dir1/dir2" for "/dir1/dir2/file.ext"), as dirname(3) does
	*/
	const string dirName() const
	{
		std::vector<char> tmp(path.c_str(),path.c_str()+path.size()+1); // dirname() may modify its argument
		return dirname(tmp.data());
	}

	/*
		returns just the filename part of the path (i.e. returns "file.ext" for "/dir1/dir2/file.ext"), as basename(3) does
	*/
	const string baseName() const
	{
		std::vector<char> tmp(path.c_str(),path.c_str()+path.size()+1); // basename() may modify its argument
		return basename(tmp.data());
	}

	/*
		returns the size of a regular file
		either returns 0 or throws an exception if it doesn't exist or wasn't accessible
	*/
	long getSize(bool throwIfError=true) const
	{
		if(!_exists)
		{
			if(throwIfError)
				throw runtime_error(string(__func__)+" -- path did not exist or was inaccessible -- '"+path+"'");
			return 0;
		}
		std::error_code ec;
		const uintmax_t size=std::filesystem::file_size(path,ec);
		return ec ? 0 : (long)size;
	}

	// returns true even if it's a link to a regular file
	bool isRegularFile() const
	{
		return std::filesystem::is_regular_file(status);
	}

	// returns true if the path is a directory
	bool isDirectory() const
	{
		return std::filesystem::is_directory(status);
	}

	bool isLink() const
	{
		std::error_code ec;
		return std::filesystem::is_symlink(std::filesystem::symlink_status(path,ec));
	}

	bool isDevice() const
	{
		return std::filesystem::is_character_file(status) || std::filesystem::is_block_file(status);
	}

	/* returns where the executable 'exeName' is first found on $PATH, or "" */
	static const string which(const string exeName)
	{
		const char *PATH=getenv("PATH");
		if(exeName.empty() || PATH==nullptr)
			return "";
		const string dirs=PATH;
		for(size_t begin=0;begin<=dirs.size();)
		{
			size_t end=dirs.find(':',begin);
			if(end==string::npos)
				end=dirs.size();
			const string dir= end>begin ? dirs.substr(begin,end-begin) : string(".");
			const string candidate=dir+dirDelim+exeName;
			std::error_code ec;
			if(std::filesystem::is_regular_file(candidate,ec) && access(candidate.c_str(),X_OK)==0)
				return candidate;
			begin=end+1;
		}
		return "";
	}

private:
	string path;
	std::filesystem::file_status status;
	bool _exists=false;
	bool _permDenied=false;
};

#endif
