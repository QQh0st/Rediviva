/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Load one image with gdk-pixbuf. The host test uses this to see whether
 * a generated loaders.cache can open a real loader module. */
#include <stdio.h>

#include <gdk-pixbuf/gdk-pixbuf.h>

int main(int argc, char **argv) {
    GError *error = NULL;
    GdkPixbuf *pixbuf;

    if (argc != 2) {
        fprintf(stderr, "usage: pix-load FILE\n");
        return 2;
    }
    pixbuf = gdk_pixbuf_new_from_file(argv[1], &error);
    if (pixbuf == NULL) {
        fprintf(stderr, "%s\n", error != NULL ? error->message : "load failed");
        return 1;
    }
    printf("OK %dx%d\n", gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf));
    g_object_unref(pixbuf);
    return 0;
}
