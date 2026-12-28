/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Roviicc
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */


#include "windowsupport.h"

#include <QByteArray>
#include <QGuiApplication>
#include <QLibrary>
#include <QScreen>
#include <QtGlobal>

#include <cstdlib>

#include "base/global.h"

#if QT_CONFIG(xcb)
#include <QtGui/qguiapplication_platform.h>
#endif

bool Design::hasTransparentWindows()
{
#if QT_CONFIG(xcb)
    const auto *x11Application = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11Application)
        return true;

    // A compositing manager owns the selection "_NET_WM_CM_Sn".
    // The library is loaded by hand, because the project does not depend on it otherwise.
    struct Cookie
    {
        unsigned int sequence = 0;
    };

    struct Reply
    {
        quint8 responseType;
        quint8 padding;
        quint16 sequence;
        quint32 length;
        quint32 value;
    };

    using Connection = xcb_connection_t *;
    static QLibrary library {u"xcb"_s, 1};
    static const auto internAtom = reinterpret_cast<Cookie (*)(Connection, quint8, quint16, const char *)>(library.resolve("xcb_intern_atom"));
    static const auto internAtomReply = reinterpret_cast<Reply *(*)(Connection, Cookie, void **)>(library.resolve("xcb_intern_atom_reply"));
    static const auto selectionOwner = reinterpret_cast<Cookie (*)(Connection, quint32)>(library.resolve("xcb_get_selection_owner"));
    static const auto selectionOwnerReply = reinterpret_cast<Reply *(*)(Connection, Cookie, void **)>(library.resolve("xcb_get_selection_owner_reply"));
    if (!internAtom || !internAtomReply || !selectionOwner || !selectionOwnerReply)
        return false;

    const Connection connection = x11Application->connection();
    const auto query = [connection](auto *replyFunction, const Cookie cookie) -> quint32
    {
        Reply *reply = replyFunction(connection, cookie, nullptr);
        const quint32 value = reply ? reply->value : 0;
        std::free(reply);
        return value;
    };

    const QByteArray name = "_NET_WM_CM_S0";
    const quint32 atom = query(internAtomReply, internAtom(connection, 0, static_cast<quint16>(name.size()), name.constData()));
    return (atom != 0) && (query(selectionOwnerReply, selectionOwner(connection, atom)) != 0);
#else
    return true;
#endif
}
