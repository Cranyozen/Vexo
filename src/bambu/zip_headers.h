#pragma once
#if __has_include(<QtGui/private/qzipreader_p.h>)
#include <QtGui/private/qzipreader_p.h>
#include <QtGui/private/qzipwriter_p.h>
#elif __has_include(<QtCore/private/qzipreader_p.h>)
#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>
#else
#include <QtCore/private/qzip_p.h>
#endif
