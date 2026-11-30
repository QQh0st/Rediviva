# Build container

**Docker containers**
- Ubuntu
  - jammy     (Ubuntu 22.04)
  - noble     (Ubuntu 24.04)
  - questing  (Ubuntu 25.10)
  - resolute  (Ubuntu 26.04)
- Debian
  - bookworm  (Debian 12)
  - trixie    (Debian 13)

**Build docker image**

Use the following command to create a docker image and tag it with `libreelec`.

```
docker build --pull -t libreelec tools/docker/noble
```

See https://docs.docker.com/engine/reference/commandline/build/ for details on `docker build` usage.

**Build the H700 image inside a container**

This tree only builds `PROJECT=Rediviva` `DEVICE=H700`. The container helper comes from LibreELEC and the image tag is still `libreelec`. Run it from this repository:

```
docker run --rm --log-driver none -v `pwd`:/build -w /build -it libreelec make image
```

```
docker run --rm --log-driver none -v `pwd`:/build -w /build -it -e PROJECT=Rediviva -e DEVICE=H700 -e ARCH=aarch64 libreelec make image
```

See https://docs.docker.com/engine/reference/commandline/run/ for details on `docker run` usage.

Note: `dockerd` is set to send all its logs to journald using the setting `--log-driver=journald` (so if you don't set the `--log-driver none` for your `docker run` these logs will be sent through to your log.
Refer:

https://github.com/LibreELEC/LibreELEC.tv/blob/1810c97fb2839486e63f6694dd093428ba24c39a/packages/addons/service/docker/source/system.d/service.system.docker.service#L12
