# Development image of the DS203 fork of the LA104 OS: firmware and programs
# (arm-none-eabi-gcc), FPGA (yosys, nextpnr and icestorm with the iCE65 L04
# patches of this repository), web pages (node, clang for wasm), user manual
# (xelatex), boards (KiCad, CadQuery) and the Claude Code CLI.
# The image holds only the tools, the repository is mounted at /work.
#   docker/dev.sh build            target full
#   docker/dev.sh build core       without LaTeX, KiCad, CadQuery
#   KICAD=none docker/dev.sh build without KiCad: 10.0 (default) | ubuntu | none
# Build context: the root of the repository (Dockerfile.dockerignore).

FROM ubuntu:24.04 AS base
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl git \
    && apt-get clean

# ---------------------------------------------------------------- FPGA tools
# the commits the patches were made for (toolchain/README.md)
FROM base AS ice65
ARG ICESTORM_COMMIT=00da9c3e6ceff056248e3451dd6fd3210d6ceec9
ARG NEXTPNR_COMMIT=5e2718b6364e189e414c35b8eef3db4d5e3c0773
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake python3 pkg-config \
      libboost-dev libboost-filesystem-dev libboost-program-options-dev libboost-iostreams-dev \
      libboost-system-dev libboost-thread-dev libeigen3-dev
COPY system/fpga_ds203/ice65/toolchain/ /patches/
RUN set -e; P=/opt/ice65; mkdir -p $P; git init -q /icestorm; cd /icestorm; \
    git remote add origin https://github.com/YosysHQ/icestorm.git; \
    git fetch -q --depth 1 origin $ICESTORM_COMMIT; git checkout -q FETCH_HEAD; \
    git apply /patches/icestorm-ice65-l04.patch; \
    make -C icepack -j"$(nproc)" PREFIX=$P; make -C icebox -j"$(nproc)" PREFIX=$P; \
    make -C icepack install PREFIX=$P; make -C icebox install PREFIX=$P; \
    cp icefuzz/timings_*.txt $P/share/icebox/
RUN set -e; P=/opt/ice65; git init -q /nextpnr; cd /nextpnr; \
    git remote add origin https://github.com/YosysHQ/nextpnr.git; \
    git fetch -q --depth 1 origin $NEXTPNR_COMMIT; git checkout -q FETCH_HEAD; \
    git submodule update -q --init --recursive --depth 1; \
    git apply /patches/nextpnr-ice65-l04.patch; \
    cmake -B build -DARCH=ice40 -DICE40_DEVICES=l04 -DICESTORM_INSTALL_PREFIX=$P -DCMAKE_INSTALL_PREFIX=$P \
      -DBUILD_PYTHON=OFF -DBUILD_GUI=OFF -DBUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Release; \
    cmake --build build -j"$(nproc)"; cmake --install build; \
    strip $P/bin/nextpnr-ice40

# ---------------------------------------------------------------- node, Claude Code
# node 22 (as the GitHub workflow) from npm; the tests of the sigrok decoders
# need Pyodide of the version in system/web/la/sigrok/get_pyodide.sh
FROM base AS node
ARG NODE_VERSION=22
ARG NPM_VERSION=10
ARG PYODIDE_VERSION=314.0.8
RUN apt-get update && apt-get install -y --no-install-recommends nodejs npm \
    && mkdir -p /opt/node /opt/pyodide \
    && npm install -g --prefix /opt/node node@$NODE_VERSION npm@$NPM_VERSION \
    && cd /opt/pyodide && npm init -y >/dev/null && npm install --no-save pyodide@$PYODIDE_VERSION
ENV PATH=/opt/node/bin:$PATH
ARG CLAUDE_VERSION=latest
RUN npm install -g --prefix /opt/node @anthropic-ai/claude-code@$CLAUDE_VERSION && claude --version

# ---------------------------------------------------------------- core
FROM base AS core
RUN apt-get update && apt-get install -y --no-install-recommends \
      gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib gdb-multiarch openocd \
      build-essential cmake clang lld iverilog \
      libboost-filesystem1.83.0 libboost-program-options1.83.0 libboost-iostreams1.83.0 \
      libboost-system1.83.0 libboost-thread1.83.0 \
      python3 python3-dev python3-venv python3-pip \
      gh gosu sudo ripgrep jq less nano vim-tiny zip unzip file xxd procps usbutils dosfstools patch \
      openssh-client bash-completion \
    && apt-get clean
COPY --from=ice65 /opt/ice65 /opt/ice65
# test_l04.sh, test_la.sh use iceunpack and icebox_vlog of the source tree
COPY --from=ice65 /icestorm/icepack /opt/ice65/src/icestorm/icepack
COPY --from=ice65 /icestorm/icebox /opt/ice65/src/icestorm/icebox
# yosys as it was used for the images 2.70 and LAFPGA 9.07: the same bits
ARG YOSYS_VERSION=0.72.0.0.post1310
RUN python3 -m venv --system-site-packages /opt/venv \
    && /opt/venv/bin/pip install --no-cache-dir yowasp-yosys==$YOSYS_VERSION numpy pillow openpyxl \
    && ln -s "$(find /opt/venv -name cells_sim.v -path '*ice40*')" /opt/ice65/cells_sim.v
ENV PATH=/opt/venv/bin:/opt/ice65/bin:/opt/node/bin:$PATH \
    YOSYS=yowasp-yosys ICESTORM=/opt/ice65/src/icestorm CS=/opt/ice65/cells_sim.v \
    PYODIDE_DIR=/opt/pyodide DISABLE_AUTOUPDATER=1 DS203_DOCKER=1
RUN nextpnr-ice40 --help 2>&1 | grep -q -- --l04 \
    && userdel ubuntu 2>/dev/null; useradd -m -u 1000 -s /bin/bash dev \
    && echo 'dev ALL=(ALL) NOPASSWD:ALL' > /etc/sudoers.d/dev \
    && git config --system --add safe.directory '*' && mkdir -p /work && chown dev:dev /work
WORKDIR /work
EXPOSE 8203
ENTRYPOINT ["/usr/local/lib/ds203/entrypoint.sh"]
CMD ["bash"]

# ---------------------------------------------------------------- full
FROM core AS full-tools
RUN apt-get update && apt-get install -y --no-install-recommends \
      texlive-xetex texlive-latex-extra texlive-latex-recommended texlive-fonts-recommended \
      texlive-lang-cyrillic texlive-pictures texlive-science fonts-dejavu \
      librsvg2-bin poppler-utils gtkwave xvfb xauth libgl1 libglx-mesa0 libegl1 \
    && apt-get clean
# KICAD: a series of the official PPA (10.0: its newest release), ubuntu (the package of the
# distribution, 7.0) or none (use the KiCad of the host)
ARG KICAD=10.0
RUN case "$KICAD" in none) exit 0;; esac; set -e; apt-get update; \
    case "$KICAD" in ubuntu) ;; *) \
      apt-get install -y --no-install-recommends software-properties-common gpg-agent; \
      add-apt-repository -y "ppa:kicad/kicad-$KICAD-releases";; esac; \
    apt-get install -y --no-install-recommends kicad kicad-symbols kicad-footprints; \
    apt-get clean; kicad-cli version; /usr/bin/python3 -c 'import pcbnew'; \
    case "$KICAD" in ubuntu) ;; *) kicad-cli version | grep -q "^$KICAD";; esac
RUN /opt/venv/bin/pip install --no-cache-dir cadquery ezdxf shapely trimesh

# the parts that change often are the last layers: dev.sh update is quick
FROM core AS core-image
COPY --from=node /opt/pyodide /opt/pyodide
COPY --from=node /opt/node /opt/node
COPY --chmod=755 docker/entrypoint.sh docker/ds /usr/local/lib/ds203/
COPY --chmod=755 docker/ds-run /usr/local/bin/ds

FROM full-tools AS full-image
COPY --from=node /opt/pyodide /opt/pyodide
COPY --from=node /opt/node /opt/node
COPY --chmod=755 docker/entrypoint.sh docker/ds /usr/local/lib/ds203/
COPY --chmod=755 docker/ds-run /usr/local/bin/ds
