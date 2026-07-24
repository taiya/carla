# Build a runtime image from a package already produced in the local checkout.
#
# Expected context: repository root (`docker build ... -f Util/Docker/RuntimeLocal.Dockerfile .`)
# Expected input: Dist/${DIST_DIR}/LinuxNoEditor from `make docker.package.local`.

FROM ubuntu:20.04

ENV DEBIAN_FRONTEND=noninteractive

RUN useradd -m carla

RUN apt-get update && apt-get install -y --no-install-recommends \
        libsdl2-2.0-0 \
        xserver-xorg \
        libvulkan1 \
        libomp5 \
        xdg-user-dirs \
        python3.8 \
        python3-pip \
        libjpeg8 \
        libtiff5 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace

ARG DIST_DIR
COPY --chown=carla:carla Dist/${DIST_DIR}/LinuxNoEditor/ .

RUN python3.8 -m pip install --no-index \
    /workspace/PythonAPI/carla/dist/carla-0.9.16-cp38-cp38-linux_x86_64.whl

ENV OMP_PROC_BIND="FALSE"
ENV OMP_NUM_THREADS="48"
ENV NVIDIA_DRIVER_CAPABILITIES="all"
ENV NVIDIA_VISIBLE_DEVICES="all"

USER carla

CMD ["/bin/bash", "CarlaUE4.sh"]
