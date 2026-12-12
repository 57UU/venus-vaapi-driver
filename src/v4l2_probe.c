// SPDX-License-Identifier: MIT
#include "v4l2_probe.h"

#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#ifndef VENUS_VAAPI_PROBE_LIMIT
#define VENUS_VAAPI_PROBE_LIMIT 64
#endif

/*
 * Venus exposes separate stateful decoder and encoder video nodes.  We scan
 * the bounded /dev/video range and remember one node for each role, rather
 * than assuming a fixed node number across boots.
 */
static int xioctl(int fd, unsigned long request, void *argument)
{
    int result;

    do {
        result = ioctl(fd, request, argument);
    } while (result < 0 && errno == EINTR);

    return result;
}

static bool qcom_venus_device(const struct v4l2_capability *cap)
{
    return strcmp((const char *)cap->driver, "qcom-venus") == 0;
}

/* Avoid opening the CAMSS camera nodes on Sirius.  Use the platform
 * driver link to skip unrelated nodes before open().  In a sandbox
 * without sysfs, keep the original VIDIOC_QUERYCAP probe. */
static bool possible_venus_node(unsigned int index)
{
    char path[80];
    char target[256];
    const char *driver;
    ssize_t length;

    snprintf(path, sizeof(path),
             "/sys/class/video4linux/video%u/device/driver", index);
    length = readlink(path, target, sizeof(target));
    if (length < 0 || (size_t)length == sizeof(target))
        return true;

    target[length] = '\0';
    driver = strrchr(target, '/');
    return strcmp(driver ? driver + 1 : target, "qcom-venus") == 0;
}

static bool device_role(const struct v4l2_capability *cap,
                        enum venus_role *role)
{
    const char *card = (const char *)cap->card;

    if (strstr(card, "decoder")) {
        *role = VENUS_ROLE_DECODER;
        return true;
    }

    if (strstr(card, "encoder")) {
        *role = VENUS_ROLE_ENCODER;
        return true;
    }

    return false;
}

static void enumerate_formats(int fd, enum venus_role role,
                              struct venus_capabilities *caps)
{
    struct v4l2_fmtdesc format = {
        .type = role == VENUS_ROLE_DECODER
                    ? V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE
                    : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
    };

    for (format.index = 0; xioctl(fd, VIDIOC_ENUM_FMT, &format) == 0;
         format.index++)
        venus_capabilities_add_fourcc(caps, role, format.pixelformat);

    format.type = role == VENUS_ROLE_DECODER
                      ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE
                      : V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    for (format.index = 0; xioctl(fd, VIDIOC_ENUM_FMT, &format) == 0;
         format.index++)
        venus_capabilities_add_raw_fourcc(caps, role,
                                           format.pixelformat);
}

static void remember_path(struct venus_capabilities *caps,
                          enum venus_role role, const char *path)
{
    char *destination;
    size_t destination_size;

    if (role == VENUS_ROLE_DECODER) {
        destination = caps->decoder_path;
        destination_size = sizeof(caps->decoder_path);
    } else {
        destination = caps->encoder_path;
        destination_size = sizeof(caps->encoder_path);
    }

    if (destination[0] == '\0')
        snprintf(destination, destination_size, "%s", path);
}

int venus_v4l2_probe_prefix(struct venus_capabilities *caps,
                            const char *device_prefix, unsigned int limit)
{
    unsigned int index;
    bool found = false;

    if (!caps || !device_prefix || limit == 0)
        return -EINVAL;

    venus_capabilities_reset(caps);

    for (index = 0; index < limit; index++) {
        struct v4l2_capability capability = { 0 };
        enum venus_role role;
        char path[64];
        int fd;

        if (snprintf(path, sizeof(path), "%s%u", device_prefix, index) >=
            (int)sizeof(path))
            return -ENAMETOOLONG;

        if (strcmp(device_prefix, "/dev/video") == 0 &&
            !possible_venus_node(index))
            continue;

        fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;

        if (xioctl(fd, VIDIOC_QUERYCAP, &capability) == 0 &&
            qcom_venus_device(&capability) &&
            device_role(&capability, &role)) {
            found = true;
            remember_path(caps, role, path);
            enumerate_formats(fd, role, caps);
        }

        close(fd);
        if (caps->decoder_path[0] && caps->encoder_path[0])
            break;
    }

    return found ? 0 : -ENODEV;
}

int venus_v4l2_probe(struct venus_capabilities *caps)
{
    return venus_v4l2_probe_prefix(caps, "/dev/video",
                                   VENUS_VAAPI_PROBE_LIMIT);
}
