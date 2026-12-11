#!/bin/sh
#
# Build the Aminet release of AHI for classic AmigaOS (m68k): a user archive
# ahiusr-<ver>-m68k.lha and a developer archive ahidev-<ver>-m68k.lha, each
# with its readme beside it.
#
# The source tree is copied to $WORKDIR/src (CR line endings removed), the
# doc and catalog tools in external/ are built there, and the tree is built
# twice out of tree: --with-cpu=68000 and --with-cpu=68020-60. The 68020-60
# build provides ahi.device.020 and paula.audio.020; everything else comes
# from the 68000 build.
#
# Needs the m68k-amigaos cross toolchain (gcc, sfdc, vasmm68k_mot) and lha
# (LHa for UNIX) on PATH, a host C compiler, GNU make and iconv, and the
# submodules external/mkguide, external/flexcat and external/robodoc:
#
#   git submodule update --init external/mkguide external/flexcat external/robodoc
#
# Environment:
#   WORKDIR     scratch directory (default: _release in the source tree)
#   OUTDIR      where the archives and readmes go (default: $WORKDIR)
#   JOBS        parallel make jobs (default: number of CPUs)
#   AMIGA_TOOLCHAIN_ENV  shell file to source for the toolchain environment
#   ALLOW_MISSING_INSTALLER=1  build without Install/ (installer script and
#               icons); for testing only
#   ALLOW_MISSING_REACTION=1   build without Prefs/AHI_ReAction, and accept
#               the MUI editor installed as Prefs/AHI; for testing only
#
set -eu

export LC_ALL=C

if [ -n "${AMIGA_TOOLCHAIN_ENV:-}" ]; then
	. "$AMIGA_TOOLCHAIN_ENV"
fi

top=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
WORKDIR=${WORKDIR:-$top/_release}
OUTDIR=${OUTDIR:-$WORKDIR}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 1)}
MAKE=${MAKE:-make}
LHA=${LHA:-lha}

die() {
	echo "build_release.sh: $*" >&2
	exit 1
}

need() {
	command -v "$1" >/dev/null 2>&1 || die "$1 not found on PATH${2:+ ($2)}"
}

need m68k-amigaos-gcc "m68k-amigaos cross toolchain"
need sfdc "m68k-amigaos cross toolchain"
need vasmm68k_mot "m68k-amigaos cross toolchain"
need m68k-amigaos-strip "m68k-amigaos cross toolchain"
need "$LHA" "LHa for UNIX"
need iconv
need cc "host C compiler for the doc tools"
need "$MAKE"

for tool in mkguide flexcat robodoc; do
	[ -n "$(ls -A "$top/external/$tool" 2>/dev/null)" ] ||
		die "external/$tool is not checked out; run: git submodule update --init external/$tool"
done

# Files from the Installer slice.
installer=$top/Install
install_files="Install AHI|icons/AHI.info|icons/Install AHI.info|icons/readme.info|icons/guide.info"
have_installer=1
IFS='|'
for f in $install_files; do
	if [ ! -f "$installer/$f" ]; then
		if [ "${ALLOW_MISSING_INSTALLER:-}" = 1 ]; then
			echo "warning: Install/$f is missing; the archive will not contain it" >&2
			have_installer=0
		else
			unset IFS
			die "Install/$f is missing (set ALLOW_MISSING_INSTALLER=1 to build a test archive without the installer)"
		fi
	fi
done
unset IFS

# A scratch directory inside the tree must be the default one, which the
# source copy leaves out.
case $WORKDIR/ in
"$top"/*) [ "$WORKDIR" = "$top/_release" ] ||
		die "WORKDIR must be outside the source tree or $top/_release" ;;
esac

mkdir -p "$WORKDIR" "$OUTDIR"
WORKDIR=$(CDPATH= cd -- "$WORKDIR" && pwd)
OUTDIR=$(CDPATH= cd -- "$OUTDIR" && pwd)
src=$WORKDIR/src
logs=$WORKDIR/logs
cd "$WORKDIR"
rm -rf src logs build-000 build-020 stage-000 stage-020 usr dev
mkdir -p src logs

run() {
	log=$1
	shift
	if ! "$@" > "$logs/$log" 2>&1; then
		tail -n 30 "$logs/$log" >&2
		die "$* failed; see $logs/$log"
	fi
}

#
# Source copy
#

echo "Copying sources to $src"
(cd "$top" && tar --exclude=./.git --exclude=.git --exclude=./_release \
	--exclude=./_build --exclude=./.worktrees -cf - .) | tar -C "$src" -xf -
cr=$(printf '\r')
grep -rlIZ "$cr" "$src" | xargs -0 -r sed -i 's/\r$//'
# One timestamp for every file: make must not regenerate configure or the
# translation files from their sources.
find "$src" -exec touch -h -d "@$(date +%s)" {} +

ver=$(cat "$src/version.ver").$(cat "$src/version.rev")
usrname=ahiusr-$ver-m68k
devname=ahidev-$ver-m68k

echo "Building the doc and catalog tools"
run externals.log sh "$src/build_externals.sh" mkguide flexcat robodoc

#
# The two CPU builds
#

build=$(sh "$src/config.guess")
for cfg in 68000:000 68020-60:020; do
	cpu=${cfg%:*}
	tag=${cfg#*:}
	echo "Building for $cpu"
	mkdir -p "build-$tag"
	(DISTDIR=$WORKDIR/stage-$tag && export DISTDIR && cd "build-$tag" &&
		run "configure-$tag.log" sh "$src/configure" --host=m68k-amigaos \
			--build="$build" --with-cpu="$cpu")
	run "bindist-$tag.log" "$MAKE" -C "build-$tag" -j"$JOBS" bindist-tree \
		"AHIARCH=m68k-amigaos >= 3.0.0"
done

s0=$WORKDIR/stage-000
s2=$WORKDIR/stage-020

#
# Check what the builds produced
#

for lang in $(cd "$src/Device/translations" && ls *.ct | sed 's/\.ct$//'); do
	[ -s "$s0/User/Catalogs/$lang/ahi.catalog" ] || die "missing catalog $lang/ahi.catalog"
done
for lang in $(cd "$src/AHI/translations" && ls *.ct | sed 's/\.ct$//'); do
	[ -s "$s0/User/Catalogs/$lang/ahiprefs.catalog" ] || die "missing catalog $lang/ahiprefs.catalog"
done
for g in User/Docs/ahiusr.guide Developer/Docs/ahidev.guide \
	 Developer/Docs/ahi.guide Developer/Docs/ahi_sub.guide; do
	[ "$(head -c 9 "$s0/$g" 2>/dev/null)" = "@database" ] || die "missing or broken guide $g"
done

prefs_mui=$s0/User/Prefs/AHI_MUI
prefs_reaction=$s0/User/Prefs/AHI_ReAction
if [ ! -f "$prefs_mui" ] && [ "${ALLOW_MISSING_REACTION:-}" = 1 ] &&
   [ -f "$s0/User/Prefs/AHI" ]; then
	echo "warning: using User/Prefs/AHI as AHI_MUI" >&2
	prefs_mui=$s0/User/Prefs/AHI
fi
[ -f "$prefs_mui" ] || die "the build installed no User/Prefs/AHI_MUI"
if [ ! -f "$prefs_reaction" ]; then
	[ "${ALLOW_MISSING_REACTION:-}" = 1 ] ||
		die "the build installed no User/Prefs/AHI_ReAction (set ALLOW_MISSING_REACTION=1 to build a test archive without it)"
	echo "warning: User/Prefs/AHI_ReAction is missing; the archive will not contain it" >&2
	prefs_reaction=
fi

#
# Archive trees
#

# put <source> <destination>
put() {
	[ -f "$1" ] || die "missing $1"
	mkdir -p "$(dirname "$2")"
	cp "$1" "$2"
}

echo "Assembling the archive trees"

a=$WORKDIR/usr/AHI
u=$a/User
put "$s0/User/Devs/ahi.device"			"$u/Devs/ahi.device.000"
put "$s2/User/Devs/ahi.device"			"$u/Devs/ahi.device.020"
# bindist strips the device but installs Paula with its symbols. One file
# per strip call: m68k-amigaos-strip can crash when given several.
mkdir -p "$u/Devs/AHI"
m68k-amigaos-strip -o "$u/Devs/AHI/paula.audio.000" "$s0/User/Devs/AHI/paula.audio"
m68k-amigaos-strip -o "$u/Devs/AHI/paula.audio.020" "$s2/User/Devs/AHI/paula.audio"
for f in C/AddAudioModes L/AHI-Handler \
	 Devs/AHI/filesave.audio Devs/AHI/void.audio \
	 Devs/AudioModes/PAULA Devs/AudioModes/FILESAVE Devs/AudioModes/VOID \
	 Devs/DOSDrivers/AUDIO Devs/DOSDrivers/AUDIO.info Prefs/AHI.info; do
	put "$s0/User/$f" "$u/$f"
done
put "$prefs_mui" "$u/Prefs/AHI_MUI"
[ -z "$prefs_reaction" ] || put "$prefs_reaction" "$u/Prefs/AHI_ReAction"
for d in "$s0"/User/Catalogs/*/; do
	lang=$(basename "$d")
	for f in "$d"*.catalog; do
		put "$f" "$u/Catalogs/$lang/$(basename "$f")"
	done
done
put "$s0/User/Docs/ahiusr.guide"	"$u/Help/ahi.guide"
put "$s0/User/Docs/ahiusr.guide"	"$a/AHI.guide"
put "$s0/ahiusr.readme"			"$a/ahiusr.readme"
for f in COPYING COPYING.LIB COPYING.DRIVERS ChangeLog; do
	put "$s0/$f" "$a/$f"
done
if [ $have_installer = 1 ]; then
	put "$installer/Install AHI"		"$a/Install AHI"
	put "$installer/icons/Install AHI.info"	"$a/Install AHI.info"
	put "$installer/icons/readme.info"	"$a/ahiusr.readme.info"
	put "$installer/icons/guide.info"	"$a/AHI.guide.info"
	put "$installer/icons/AHI.info"		"$WORKDIR/usr/AHI.info"
fi

a=$WORKDIR/dev/AHI
mkdir -p "$a"
cp -R "$s0/Developer" "$a/Developer"
put "$s0/ahidev.readme"		"$a/ahidev.readme"
put "$s0/ahidev.readme.info"	"$a/ahidev.readme.info"
for f in COPYING COPYING.LIB COPYING.DRIVERS ChangeLog; do
	put "$s0/$f" "$a/$f"
done
if [ $have_installer = 1 ]; then
	put "$installer/icons/AHI.info" "$WORKDIR/dev/AHI.info"
fi

# Shipped text is Latin-1. Text that is valid UTF-8 is converted; iconv
# fails on characters Latin-1 cannot hold. Other text is Latin-1 already.
find "$WORKDIR/usr" "$WORKDIR/dev" -type f -print | while IFS= read -r f; do
	grep -Iq . "$f" || continue
	grep -q "$(printf '[\200-\377]')" "$f" || continue
	iconv -f UTF-8 -t UTF-8 "$f" >/dev/null 2>&1 || continue
	iconv -f UTF-8 -t ISO-8859-1 "$f" > "$f.latin1" ||
		die "${f#$WORKDIR/} has characters that Latin-1 cannot hold"
	mv "$f.latin1" "$f"
done

#
# Archives
#

# pack <tree> <archive>: level-1 headers; level 0 from LHa for UNIX writes
# 0xFF as the path separator. Amiga file names are Latin-1 (catalog drawers
# such as "français"); the names on this side are UTF-8.
lha_names="--system-kanji-code=utf8 --archive-kanji-code=latin1"
pack() {
	tree=$1
	archive=$2
	list=$logs/$(basename "$archive" .lha).list
	rm -f "$archive"
	cd "$tree"
	set --
	while IFS= read -r f; do
		set -- "$@" "$f"
	done <<EOF
$(find . -type f | sed 's|^\./||' | sort)
EOF
	run "lha-$(basename "$archive").log" "$LHA" c1o5 $lha_names "$archive" "$@"
	run "$(basename "$list")" "$LHA" l $lha_names "$archive"
	count=$(sed -n 's/^ Total *\([0-9]*\) files* .*/\1/p' "$list")
	[ "$count" = $# ] || die "$archive holds ${count:-no} files instead of $#"
	cd "$WORKDIR"
}

echo "Packing $usrname.lha and $devname.lha"
pack "$WORKDIR/usr" "$OUTDIR/$usrname.lha"
pack "$WORKDIR/dev" "$OUTDIR/$devname.lha"
cp "$WORKDIR/usr/AHI/ahiusr.readme" "$OUTDIR/$usrname.readme"
cp "$WORKDIR/dev/AHI/ahidev.readme" "$OUTDIR/$devname.readme"

echo "Done:"
(cd "$OUTDIR" && ls -l "$usrname.lha" "$usrname.readme" "$devname.lha" "$devname.readme")
(cd "$WORKDIR/usr/AHI/User/Devs" && sha256sum ahi.device.000 ahi.device.020 \
	AHI/paula.audio.000 AHI/paula.audio.020)
