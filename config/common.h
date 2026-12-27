#ifndef rezound_COMMON_H
#define rezound_COMMON_H

/* for things like UINT64_C() and PRIx64 from stdint.h */
#define __STDC_CONSTANT_MACROS
#define __STDC_FORMAT_MACROS

/* common.h -- This file will deal with low-level portability problems. It
 * should be included at the top of every package file. */

// TODO work to remove this global namespace directive and support things properly in the .h and .cpp
namespace std {}
using namespace std;

#include "config/config.h"

#include <stddef.h>

// WORDS_BIGENDIAN is defined on big-endian hosts, for code that must choose
// at preprocessing time (misc/endian_util.h checks it against std::endian)
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
#	define WORDS_BIGENDIAN 1
#endif

#ifdef __GNUC__ //Using gcc
# define __func__ __PRETTY_FUNCTION__
#endif //__GNUC__

/* include code that determines the platform, and may supply missing function implementations */
#include "platform/platform.h"

/* 
 * Include this now so that it can't be included later and then the #define gettext(a)-to-nothing 
 * below won't mutate the header file's declaration 
 */
#ifdef HAVE_LIBINTL
	#include <libintl.h>
#endif 

#ifdef ENABLE_NLS
	/* this avoids having gettext("") return junk instead of a simple "" */
	#define gettext(String) ((String)==NULL ? NULL : ( (String)[0]==0 ? "" : gettext(String) ))
	#define _(String) gettext (String)
#else
	#define _(String) String
	#define gettext(String) String
#endif

// NOOP for gettext
#define N_(String) String

/* determine if pitch/tempo changing is available */
#ifdef HAVE_LIBSOUNDTOUCH
	#define AVAIL_PITCH_CHANGE
	#define AVAIL_TEMPO_CHANGE
#endif


/* Access specifiers for class members that unit tests need to reach.  Write
 * PRIVATE: or PROTECTED: instead of private: or protected:, and a test target
 * can compile with -DPRIVATE=public -DPROTECTED=public to open them up. */
#ifndef PUBLIC
	#define PUBLIC public
#endif
#ifndef PROTECTED
	#define PROTECTED protected
#endif
#ifndef PRIVATE
	#define PRIVATE private
#endif


#endif /* COMMON_H */
