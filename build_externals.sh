#!/bin/sh
#
# Build the tools in external/ that the AHI build uses.
#
#   build_externals.sh [mkguide] [flexcat] [robodoc] [openpci]
#
# mkguide (makeinfo with AmigaGuide output), FlexCat and RoboDoc are host
# tools; configure finds them in their source directories. OpenPCI is built
# with the m68k cross compiler. Without arguments every checked-out tool is
# built. A tool named on the command line must be checked out:
#
#   git submodule update --init external/<name>
#
set -eu

top=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ext=$top/external

checked_out() {
	[ -n "$(ls -A "$ext/$1" 2>/dev/null)" ]
}

if [ $# -eq 0 ]; then
	for tool in mkguide flexcat robodoc OpenPCI; do
		if checked_out "$tool"; then
			set -- "$@" "$tool"
		fi
	done
fi

for tool in "$@"; do
	case $tool in
	mkguide)	dir=mkguide ;;
	flexcat)	dir=flexcat ;;
	robodoc)	dir=robodoc ;;
	openpci|OpenPCI) dir=OpenPCI ;;
	*)	echo "$0: unknown tool '$tool'" >&2; exit 2 ;;
	esac
	if ! checked_out "$dir"; then
		echo "$0: external/$dir is not checked out; run" >&2
		echo "  git submodule update --init external/$dir" >&2
		exit 1
	fi

	echo "Building $dir"
	case $dir in
	mkguide)
		# makeinfo with AmigaGuide output, in the guise of mkguide
		make -C "$ext/mkguide/src" all ;;
	flexcat)
		make -C "$ext/flexcat" bootstrap OS=unix
		PATH=$PATH:$ext/flexcat/src/bin_unix
		make -C "$ext/flexcat" OS=unix bin_unix/flexcat ;;
	robodoc)
		make -C "$ext/robodoc" ;;
	OpenPCI)
		make -C "$ext/OpenPCI" -f makefile_m68k ;;
	esac
done

#Prometheus.card
#make -C ./external/Prometheus/PrometheusCard -f makefiles/gcc/makefile

#Prometheus.library / exe
#make -C ./external/Prometheus/PromLib -f makefiles/gcc/makefile
