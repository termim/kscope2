# KScope 1.6.2 reference build on Debian 5 "lenny" (KDE 3.5.10, Qt 3.3.8, gcc 4.3).
#
# Build from the repository root (the context must contain the source tree):
#   docker build -f tools/reference/Dockerfile -t kscope-reference:1.6.2 .
# Run with tools/reference/run.sh.
#
# Builds THIS source tree unmodified with its shipped configure script. The image also
# carries the 2008-era tools KScope 1.6.2 was written against (cscope 15.6,
# Exuberant Ctags 5.7, graphviz 2.20) and Xvfb/x11vnc for headless use.
FROM debian/eol:lenny@sha256:c3ccfeb011d015021c84da0a502d9328dc17bdc1ca16ee503bac98a537305691

ENV DEBIAN_FRONTEND=noninteractive LC_ALL=C

# The lenny archive keys are expired; packages come from archive.debian.org.
# kdebase-dev provides libkateinterfaces (-lkateinterfaces in src/Makefile.am).
RUN apt-get -o Acquire::Check-Valid-Until=false update \
 && apt-get install -y --force-yes --no-install-recommends \
      g++ make flex bison \
      kdelibs4-dev kdebase-dev libqt3-mt-dev \
      cscope exuberant-ctags graphviz \
      xvfb x11vnc xauth xfonts-base \
 && apt-get clean

COPY . /usr/src/kscope-1.6.2
WORKDIR /usr/src/kscope-1.6.2

# --prefix=/usr so KDE finds the installed data files (kscope_config, kscopeui.rc).
RUN ./configure --prefix=/usr --with-qt-dir=/usr/share/qt3 \
 && make \
 && make install

# Capture-script prerequisites (cc) are part of g++ above.
WORKDIR /work
CMD ["kscope"]
