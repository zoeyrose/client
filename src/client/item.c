/*************************************************************************
 *           Atrinik, a Multiplayer Online Role Playing Game             *
 *                                                                       *
 *   Copyright (C) 2009-2014 Zoey Rose and Atrinik Development Team      *
 *                                                                       *
 * Fork from Crossfire (Multiplayer game for X-windows).                 *
 *                                                                       *
 * This program is free software; you can redistribute it and/or modify  *
 * it under the terms of the GNU General Public License as published by  *
 * the Free Software Foundation; either version 2 of the License, or     *
 * (at your option) any later version.                                   *
 *                                                                       *
 * This program is distributed in the hope that it will be useful,       *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 * GNU General Public License for more details.                          *
 *                                                                       *
 * You should have received a copy of the GNU General Public License     *
 * along with this program; if not, write to the Free Software           *
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.             *
 *                                                                       *
 * The author can be reached at admin@atrinik.org                        *
 ************************************************************************/

/**
 * @file
 * Object management.
 */

#include <global.h>
#include <client_socket.h>
#include <animations.h>
#include <region_map.h>
#include <toolkit/packet.h>

/**
 * Pool for objects.
 */
static mempool_struct *pool_object;

/**
 * Initialize the object system.
 */
void object_init(void) {
    toolkit_import(mempool);

    pool_object = mempool_create("objects",
                                 NROF_ITEMS,
                                 sizeof(object),
                                 MEMPOOL_ALLOW_FREEING,
                                 NULL,
                                 NULL,
                                 NULL,
                                 NULL);
    objects_init();
}

/**
 * Deinitialize the object system.
 */
void object_deinit(void) {
    objects_deinit();
}

/**
 * Frees all objects in a list.
 * @param op
 * Start of the list.
 */
void objects_free(object *op) {
    object *next;

    while (op) {
        if (op->itype == TYPE_SPELL) {
            spells_remove(op);
        } else if (op->itype == TYPE_SKILL) {
            skills_remove(op);
        } else if (op->itype == TYPE_FORCE || op->itype == TYPE_POISONING) {
            widget_active_effects_remove(cur_widget[ACTIVE_EFFECTS_ID], op);
        }

        if (op->inv) {
            objects_free(op->inv);
        }

        next = op->next;
        mempool_return(pool_object, op);
        op = next;
    }
}

/**
 * Find an object inside another object, but not inside inventories.
 * @param op
 * Object to search in.
 * @param tag
 * ID of the object we're looking for.
 * @return
 * Matching object if found, NULL otherwise.
 */
object *object_find_object_inv(object *op, tag_t tag) {
    for (object *tmp = op->inv; tmp != NULL; tmp = tmp->next) {
        if (tmp->tag == tag) {
            return op;
        }
    }

    return NULL;
}

/**
 * Find an object inside another object by its tag.
 * @param op
 * Object to search in.
 * @param tag
 * ID of the object we're looking for.
 * @return
 * Matching object if found, NULL otherwise.
 */
object *object_find_object(object *op, tag_t tag) {
    for (; op != NULL; op = op->next) {
        if (op->tag == tag) {
            return op;
        } else if (op->inv != NULL) {
            object *tmp = object_find_object(op->inv, tag);
            if (tmp != NULL) {
                return tmp;
            }
        }
    }

    return NULL;
}

/**
 * Attempts to find an object by its tag, wherever it may be.
 * @param tag
 * Tag to look for.
 * @return
 * Matching object if found, NULL otherwise.
 */
object *object_find(tag_t tag) {
    /* In interface GUI. */
    if (cpl.interface_objects != NULL) {
        object *op = object_find_object(cpl.interface_objects->inv, tag);
        if (op != NULL) {
            return op;
        }
    }

    /* Below the player. */
    if (cpl.below != NULL) {
        object *op = object_find_object(cpl.below, tag);
        if (op != NULL) {
            return op;
        }
    }

    /* Open container. */
    if (cpl.sack != NULL) {
        object *op = object_find_object(cpl.sack, tag);
        if (op != NULL) {
            return op;
        }
    }

    /* Last attempt, inside the player. */
    return object_find_object(cpl.ob, tag);
}

/**
 * Remove an object.
 * @param op
 * What to remove.
 */
void object_remove(object *op) {
    if (op == NULL || op == cpl.ob || op == cpl.below) {
        return;
    }

    if (op->itype == TYPE_SPELL) {
        spells_remove(op);
    } else if (op->itype == TYPE_SKILL) {
        skills_remove(op);
    } else if (op->itype == TYPE_FORCE || op->itype == TYPE_POISONING) {
        widget_active_effects_remove(cur_widget[ACTIVE_EFFECTS_ID], op);
    }

    object_redraw(op);

    if (op->inv != NULL) {
        object_remove_inventory(op);
    }

    if (op->prev != NULL) {
        op->prev->next = op->next;
    } else if (op->env != NULL) {
        op->env->inv = op->next;
    }

    if (op->next != NULL) {
        op->next->prev = op->prev;
    }

    if (op->itype == TYPE_REGION_MAP) {
        region_map_fow_update(MapData.region_map);
        minimap_redraw_flag = 1;
    }

    mempool_return(pool_object, op);
}

/**
 * Remove all items in object's inventory.
 * @param op
 * The object to remove inventory of.
 */
void object_remove_inventory(object *op) {
    if (!op) {
        return;
    }

    if (op == cpl.sack) {
        cpl.sack = NULL;
    }

    object_redraw(op);

    for (object *tmp = op->inv, *next; tmp != NULL; tmp = next) {
        next = tmp->next;

        if (tmp == cpl.sack) {
            continue;
        }

        object_remove(tmp);
    }
}

/**
 * Adds an object to inventory of 'env'.
 * @param env
 * Which object to add to.
 * @param op
 * Object to add.
 * @param bflag
 * If 1, the object will be added to the end of the
 * inventory instead of the start.
 */
static void object_add(object *env, object *op, int bflag) {
    object *tmp;

    if (!op) {
        return;
    }

    if (!bflag) {
        op->next = env->inv;

        if (op->next) {
            op->next->prev = op;
        }

        op->prev = NULL;
        env->inv = op;
        op->env = env;
    } else {
        for (tmp = env->inv; tmp && tmp->next; tmp = tmp->next) {}

        op->next = NULL;
        op->prev = tmp;
        op->env = env;

        if (!tmp) {
            env->inv = op;
        } else {
            if (tmp->next) {
                tmp->next->prev = op;
            }

            tmp->next = op;
        }
    }
}

/**
 * Transfer the entire inventory of 'op' into 'to'.
 * @param op
 * Object to transfer the inventory of.
 * @param to
 * Object to receive the items.
 */
void object_transfer_inventory(object *op, object *to) {
    for (object *tmp = op->inv, *next; tmp != NULL; tmp = next) {
        next = tmp->next;

        if (tmp->prev != NULL) {
            tmp->prev->next = tmp->next;
        } else if (tmp->env != NULL) {
            tmp->env->inv = tmp->next;
        }

        if (tmp->next != NULL) {
            tmp->next->prev = tmp->prev;
        }

        object_add(to, tmp, 1);
    }
}

/**
 * Creates a new object and inserts it into 'env'.
 * @param env
 * Which object to insert the created object into. Can be NULL
 * not to insert the created object anywhere.
 * @param tag
 * The object's ID.
 * @param bflag
 * If 1, the object will be added to the end of the
 * inventory instead of the start.
 * @return
 * The created object.
 */
object *object_create(object *env, tag_t tag, int bflag) {
    object *op = mempool_get(pool_object);

    op->tag = tag;

    if (env != NULL) {
        object_add(env, op, bflag);
    }

    object_redraw(op);

    return op;
}

/**
 * Toggle the locked status of an object.
 * @param op
 * Object.
 */
void toggle_locked(object *op) {
    packet_struct *packet;

    /* If object is on the ground, don't lock it. */
    if (!op || !op->env || op->env->tag == 0) {
        return;
    }

    packet = packet_new(SERVER_CMD_ITEM_LOCK, 8, 0);
    packet_writer_write_uint32(packet, op->tag);
    socket_send_packet(packet);
}

/**
 * Update the marked object.
 * @param op
 * The object.
 */
void object_send_mark(object *op) {
    packet_struct *packet;

    /* If object is on the ground, don't mark it. */
    if (!op || !op->env || op->env->tag == 0) {
        return;
    }

    if (cpl.mark_count == op->tag) {
        cpl.mark_count = 0;
    } else {
        cpl.mark_count = op->tag;
    }

    object_redraw(op);

    packet = packet_new(SERVER_CMD_ITEM_MARK, 8, 0);
    packet_writer_write_uint32(packet, op->tag);
    socket_send_packet(packet);
}

void object_redraw(object *op) {
    object *env;

    HARD_ASSERT(op != NULL);

    if (op->env == NULL) {
        return;
    }

    env = op->env;

    if (env == cpl.sack) {
        env = cpl.sack->env;
    }

    if (env == cpl.interface_objects) {
        interface_redraw();
    } else if (env == cpl.below) {
        widget_redraw_type_id(INVENTORY_ID, "below");
    } else {
        widget_redraw_type_id(INVENTORY_ID, "main");
        /* TODO: This could be more sophisticated... */
        WIDGET_REDRAW_ALL(QUICKSLOT_ID);
    }
}

/**
 * Deinitialize the various objects of ::cpl structure.
 */
void objects_deinit(void) {
    objects_free(cpl.below);
    objects_free(cpl.ob);
}

/**
 * Initializes the various objects of ::cpl structure.
 */
void objects_init(void) {
    cpl.ob = mempool_get(pool_object);
    cpl.below = mempool_get(pool_object);

    cpl.below->weight = -111;
}

/**
 * Animate one object.
 * @param ob
 * The object to animate.
 * @return
 * 1 if the object changed face, 0 otherwise.
 */
int object_animate(object *ob) {
    bool ret = false;

    if (ob->glow_speed > 1) {
        ob->glow_state++;

        if (ob->glow_state > ob->glow_speed) {
            ob->glow_state = 0;
        }

        ret = true;
    }

    if (ob->animation_id > 0 && ob->anim_speed) {
        Animations *animation = animation_get(ob->animation_id);
        if (animation == NULL) {
            LOG(ERROR,
                "Disabling invalid object animation (tag: %" PRIu32
                ", face: %u, animation: %u, direction: %u)",
                ob->tag,
                ob->face,
                ob->animation_id,
                ob->direction);
            ob->animation_id = 0;
            return ret;
        }

        ob->last_anim++;

        if (ob->last_anim >= ob->anim_speed) {
            ob->anim_state++;
            if (ob->anim_state >= animation->frame) {
                ob->anim_state = 0;
            }

            uint16_t face;
            if (!animation_get_face(ob->animation_id, ob->direction, ob->anim_state, &face)) {
                LOG(ERROR,
                    "Disabling invalid object animation frame (tag: %" PRIu32
                    ", face: %u, animation: %u, direction: %u, state: %u)",
                    ob->tag,
                    ob->face,
                    ob->animation_id,
                    ob->direction,
                    ob->anim_state);
                ob->animation_id = 0;
                return ret;
            }

            ob->face = face;
            ob->last_anim = 0;
            ret = true;
        }
    }

    return ret;
}

/**
 * Animate the inventory of an object.
 * @param op
 * The object, such as cpl.ob, cpl.below, etc.
 */
static void animate_inventory(object *op) {
    object *tmp;

    for (tmp = op->inv; tmp != NULL; tmp = tmp->next) {
        if (!object_animate(tmp)) {
            continue;
        }

        /* Applied item inside the player, redraw the player doll -- most items
         * that can be applied are visible in the player doll. */
        if (op == cpl.ob && tmp->flags & CS_FLAG_APPLIED) {
            WIDGET_REDRAW_ALL(PDOLL_ID);
        }

        object_redraw(tmp);
    }
}

/**
 * Animate all possible objects.
 */
void animate_objects(void) {
    animate_inventory(cpl.ob);
    animate_inventory(cpl.below);

    if (cpl.sack != NULL) {
        animate_inventory(cpl.sack);
    }

    if (cpl.interface_objects != NULL) {
        animate_inventory(cpl.interface_objects);
    }
}

/**
 * Draw the object, centering it. Animation offsets are taken into
 * account for perfect centering, even with different image sizes in
 * animation.
 *
 * @param surface
 * Surface to render on.
 * @param tmp
 * Object to show.
 * @param x
 * X position.
 * @param y
 * Y position.
 * @param w
 * Maximum width.
 * @param h
 * Maximum height.
 * @param fit
 * Whether to fit the object into the maximum width/height by
 * zooming it as necessary.
 */
void object_show_centered(SDL_Surface *surface, object *tmp, int x, int y, int w, int h, bool fit) {
    HARD_ASSERT(surface != NULL);
    HARD_ASSERT(tmp != NULL);

    sprite_struct *sprite = image_get_sprite(tmp->face);
    if (sprite == NULL || sprite->bitmap == NULL) {
        return;
    }

    sprite_struct *layout_sprite = sprite;

    /* If the item is animated, try to use the first animation face for
     * coordinate calculations to prevent 'jumping' of the animation. */
    if (tmp->animation_id > 0) {
        uint16_t layout_face;
        if (animation_get_face(tmp->animation_id, tmp->direction, 0, &layout_face)) {
            sprite_struct *candidate = image_get_sprite(layout_face);
            if (candidate != NULL && candidate->bitmap != NULL) {
                layout_sprite = candidate;
            }
        }
    }

    int visible_width =
        layout_sprite->bitmap->w - layout_sprite->border_left - layout_sprite->border_right;
    int visible_height =
        layout_sprite->bitmap->h - layout_sprite->border_up - layout_sprite->border_down;
    if (visible_width <= 0 || visible_height <= 0 || w <= 0 || h <= 0) {
        return;
    }

    int glow_padding = tmp->glow[0] != '\0' ? SPRITE_GLOW_SIZE : 0;
    double zoom = 1.0;
    if (fit) {
        int available_width = MAX(1, w - glow_padding * 2);
        int available_height = MAX(1, h - glow_padding * 2);
        zoom =
            MIN((double)available_width / visible_width, (double)available_height / visible_height);
    }

    int zoom_percent = MAX(1, (int)lround(zoom * 100.0));
    zoom = zoom_percent / 100.0;
    int rendered_width = (int)lround(visible_width * zoom) + glow_padding * 2;
    int rendered_height = (int)lround(visible_height * zoom) + glow_padding * 2;
    int destination_x = x + (w - rendered_width) / 2 + glow_padding -
                        (int)lround(layout_sprite->border_left * zoom);
    int destination_y =
        y + (h - rendered_height) / 2 + glow_padding - (int)lround(layout_sprite->border_up * zoom);

    /* Animation frames share a bottom-center anchor. Their source canvas can
     * vary without changing the stable layout established by the first face. */
    if (layout_sprite != sprite) {
        destination_x += (int)lround((layout_sprite->bitmap->w - sprite->bitmap->w) * zoom / 2.0);
        destination_y += (int)lround((layout_sprite->bitmap->h - sprite->bitmap->h) * zoom);
    }

    sprite_effects_t effects;
    memset(&effects, 0, sizeof(effects));
    snprintf(VS(effects.glow), "%s", tmp->glow);
    effects.glow_speed = tmp->glow_speed;
    effects.glow_state = tmp->glow_state;
    effects.zoom_x = zoom_percent;
    effects.zoom_y = zoom_percent;

    if (effects.glow[0] != '\0') {
        BIT_SET(effects.flags, SPRITE_FLAG_DARK);
        effects.dark_level = 0;
    }

    SDL_Rect previous_clip;
    if (!SDL_GetSurfaceClipRect(surface, &previous_clip)) {
        return;
    }

    SDL_Rect cell = {.x = x, .y = y, .w = w, .h = h};
    SDL_Rect clip;
    if (!SDL_GetRectIntersection(&previous_clip, &cell, &clip) ||
        !SDL_SetSurfaceClipRect(surface, &clip)) {
        return;
    }

    surface_show_effects(surface, destination_x, destination_y, NULL, sprite->bitmap, &effects);
    SDL_SetSurfaceClipRect(surface, &previous_clip);
}
