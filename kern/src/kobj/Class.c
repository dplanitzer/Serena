//
//  Class.c
//  kernel
//
//  Created by Dietmar Planitzer on 11/16/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "Object.h"
#include <assert.h>
#include <string.h>
#include <kern/kalloc.h>
#include <kern/kernlib.h>
#ifndef __DISKIMAGE__
#include <kern/log.h>

extern char _class;
extern char _eclass;
#endif


void _RegisterClass(Class* _Nonnull pClass)
{
    if ((pClass->flags & CLASSF_INITIALIZED) != 0) {
        return;
    }

    // Make sure that the super class is registered
    Class* pSuperClass = pClass->super;
    if (pSuperClass) {
        _RegisterClass(pSuperClass);
    }


    // Make sure that our method table and instance layout extend the ones of
    // the super class. This catches a class whose super class doesn't match the
    // super class named in its class_func_defs()
    if (pSuperClass) {
        if (pClass->methodCount < pSuperClass->methodCount) {
            fatal("RegisterClass: %s has fewer methods than its super class %s\n", pClass->name, pSuperClass->name);
            // NOT REACHED
        }
        if (pClass->instanceSize < pSuperClass->instanceSize) {
            fatal("RegisterClass: %s is smaller than its super class %s\n", pClass->name, pSuperClass->name);
            // NOT REACHED
        }
    }


    // Copy the super class vtable
    if (pSuperClass) {
        memcpy(pClass->vtable, pSuperClass->vtable, pSuperClass->methodCount * sizeof(MethodImpl));
    }


    // Initialize our vtable with the methods from our method list
    const struct MethodDecl* pCurMethod = pClass->methodList;
    while (pCurMethod->method) {
        // Make sure that the method slot is inside of our vtable
        if ((pCurMethod->offset % sizeof(MethodImpl)) != 0
            || (pCurMethod->offset / sizeof(MethodImpl)) >= pClass->methodCount) {
            fatal("RegisterClass: invalid %s method offset %zu\n", pClass->name, pCurMethod->offset);
            // NOT REACHED
        }

        MethodImpl* pSlot = (MethodImpl*)((char*)pClass->vtable + pCurMethod->offset);

        *pSlot = pCurMethod->method;
        pCurMethod++;
    }


    // Make sure that none of the VTable entries is NULL or a bogus pointer
    const size_t parentMethodCount = (pSuperClass) ? pSuperClass->methodCount : 0;
    for (size_t i = parentMethodCount; i < pClass->methodCount; i++) {
        if (pClass->vtable[i] == NULL) {
            fatal("RegisterClass: missing %s method at vtable index #%zu\n", pClass->name, i);
            // NOT REACHED
        }
    }

    pClass->flags |= CLASSF_INITIALIZED;
}

#ifndef __DISKIMAGE__
// Scans the "__class" data section bounded by the '_class' and '_eclass' linker
// symbols for class records and:
// - builds the vtable for each class
// - validates the vtable
// Must be called after the DATA and BSS segments have been established and before
// any code is invoked that might use objects.
// Note that this function is not concurrency safe.
void RegisterClasses(void)
{
    Class* pClass = (Class*)&_class;
    Class* pEndClass = (Class*)&_eclass;

    if ((((uintptr_t)pClass) & (sizeof(void*) - 1)) != 0
        || ((size_t)((char*)pEndClass - (char*)pClass) % sizeof(Class)) != 0) {
        fatal("RegisterClasses: malformed __class section\n");
        // NOT REACHED
    }

    while (pClass < pEndClass) {
        _RegisterClass(pClass);
        pClass++;
    }
}
#endif /* __DISKIMAGE__ */
