#include "server.h"
#include "settings.h"
#include "room.h"
#include "engine.h"
#include "nativesocket.h"
#include "serverinfostruct.h"
#include "qtupnpportmapping.h"
#include "defines.h"

using namespace QSanProtocol;

Server::Server(QObject *parent)
	: QObject(parent)//, created_successfully(true)
{
	server = new NativeServerSocket;
	server->setParent(this);
	playerCount = 0;

	upnpPortMapping=nullptr;
	networkReply=nullptr;
	serverListFirstReg=true;

	//synchronize ServerInfo on the server side to avoid ambiguous usage of Config and ServerInfo
	ServerInfo.parse(Sanguosha->getSetupString());

	created_successfully = createNewRoom()!=nullptr;

	connect(server, SIGNAL(new_connection(ClientSocket *)), this, SLOT(processNewConnection(ClientSocket *)));
}

void Server::broadcast(const QString &msg)
{
	JsonArray arg;
	arg << "." << msg.toUtf8().toBase64();

	Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, S_COMMAND_SPEAK);
	packet.setMessageBody(arg);
	foreach(Room *room, rooms)
		room->broadcastInvoke(&packet);
}

bool Server::listen()
{
	return created_successfully && server->listen();
}

void Server::daemonize()
{
	server->daemonize();
}

Room *Server::createNewRoom()
{
	current = new Room(this, Config.GameMode);
	if (!current->getLuaState()) {
		delete current;
		return nullptr;
	}
	rooms.insert(current);

	connect(current, SIGNAL(room_message(QString)), this, SIGNAL(server_message(QString)));
	connect(current, SIGNAL(game_over(QString)), this, SLOT(gameOver()));

	return current;
}

void Server::processNewConnection(ClientSocket *socket)
{
	QString addr = socket->peerAddress();

	if (Config.value("BannedIP").toStringList().contains(addr)) {
		socket->disconnectFromHost();
		emit server_message(tr("Forbid the connection of address %1").arg(addr));
		return;
	}

	if (Config.ForbidSIMC) {
		if (addresses.contains(addr)) {
			socket->disconnectFromHost();
			emit server_message(tr("Forbid the connection of address %1").arg(addr));
			return;
		}
		addresses.insert(addr);
	}

	connect(socket, SIGNAL(disconnected()), this, SLOT(cleanup()));

	Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, S_COMMAND_CHECK_VERSION);
	packet.setMessageBody(QString("%1:%2").arg(Sanguosha->getVersion()).arg(Sanguosha->getCardCount()));
	socket->send(packet.toString());

	Packet packet2(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, S_COMMAND_SETUP);
	packet2.setMessageBody(QString("%1:%2").arg(Sanguosha->getSetupString()).arg(playerCount));
	socket->send(packet2.toString());
	playerCount++;

	emit server_message(tr("%1 connected").arg(socket->peerName()));

	connect(socket, SIGNAL(message_got(const char *)), this, SLOT(processRequest(const char *)));
	socket->timerSignup.start(30000);
}

void Server::processRequest(const char *request)
{
	ClientSocket *socket = qobject_cast<ClientSocket *>(sender());
	socket->disconnect(this, SLOT(processRequest(const char *)));
	socket->timerSignup.stop();

	Packet signup;
	if (!signup.parse(request) || signup.getCommandType() != S_COMMAND_SIGNUP) {
		emit server_message(tr("Invalid signup string: %1").arg(request));
		QSanProtocol::Packet packet(S_SRC_ROOM | S_TYPE_NOTIFICATION | S_DEST_CLIENT, S_COMMAND_WARN);
		packet.setMessageBody("INVALID_FORMAT");
		socket->send(packet.toString());
		socket->disconnectFromHost();
		return;
	}

	const JsonArray &body = signup.getMessageBody().value<JsonArray>();
	bool reconnection_enabled = body[0].toBool();
	QString screen_name = QString::fromUtf8(QByteArray::fromBase64(body[1].toString().toLatin1()));
	QString avatar = body[2].toString();

	if (reconnection_enabled) {
		bool has = false;
		foreach (QString objname, name2objname.values(screen_name)) {
			ServerPlayer *player = players.value(objname,nullptr);
			if (player) {
				has = true;
				if(player->getState()!="offline"||player->getRoom()->isFinished()) continue;
				player->getRoom()->reconnect(player, socket);
				return;
			}
		}
		if(has) return;
	}

	if (!current || current->isFull() || current->isFinished()) {
		if (!createNewRoom()) return;
	}

	ServerPlayer *player = current->addSocket(socket);
	current->signup(player, screen_name, avatar, false);
	emit newPlayer(player);
}

void Server::cleanup()
{
	playerCount--;
	if (Config.ForbidSIMC){
		const ClientSocket *socket = qobject_cast<const ClientSocket *>(sender());
		addresses.remove(socket->peerAddress());
	}
}

void Server::signupPlayer(ServerPlayer *player)
{
	name2objname.insert(player->screenName(), player->objectName());
	players.insert(player->objectName(), player);
}

void Server::gameOver()
{
	Room *room = qobject_cast<Room *>(sender());
	rooms.remove(room);

	foreach(ServerPlayer *player, room->findChildren<ServerPlayer *>()) {
		name2objname.remove(player->screenName(), player->objectName());
		players.remove(player->objectName());
	}
}

void Server::checkUpnpAndListServer()
{
	if(Config.value("serverconfig/upnp",true).toBool()) {
		if(upnpPortMapping) upnpPortMapping->deleteLater();
		upnpPortMapping = new QtUpnpPortMapping();
		connect(upnpPortMapping,SIGNAL(finished()),this,SLOT(upnpFinished()));
		upnpPortMapping->addPortMapping(Config.ServerPort,Config.ServerPort,"Sanguosha",true);
		QTimer::singleShot(10000,this,SLOT(upnpTimeout()));
	} else if(Config.value("serverconfig/addtolistserver").toBool())
		addToListServer();
}

void Server::upnpFinished()
{
	disconnect(upnpPortMapping,0,0,0);
	if(Config.value("serverconfig/addtolistserver").toBool())
		addToListServer();
}

void Server::addToListServer()
{
	if(Config.value("OfficialServer").toBool())
		tryTimes=5;
	else
		tryTimes=3;
	sendListServerRequest();
}

void Server::sendListServerRequest()
{
	QString regUrl=Config.value("slconfig/regurl",SERVERLIST_URL_DEFAULTREG).toString();
	regUrl+="?p="+QString::number(Config.ServerPort);
	if(!serverListFirstReg)
		regUrl+="&r=1";
	if(networkReply) networkReply->deleteLater();
	networkReply = networkAccessManager.get(QNetworkRequest(QUrl(regUrl)));
	connect(networkReply,SIGNAL(finished()),this,SLOT(listServerReply()));
}

void Server::upnpTimeout()
{
	if(upnpPortMapping) {
		upnpPortMapping->deleteLater();
		upnpPortMapping = nullptr;
	}
}

void Server::listServerReply()
{
	char buf;
	bool isOK = false, isOfficialServer = Config.value("OfficialServer",false).toBool();
	if(networkReply->bytesAvailable()==1) {
		networkReply->read(&buf,1);
		if(buf == '1') {
			emit server_message("加入列表服务器失败 失败原因：外网无法访问此服务器。");
			if(!isOfficialServer) {
				networkReply->deleteLater();
				networkReply = nullptr;
				return;
			}
		} else if(buf == '0') {
			isOK = true;
			serverListFirstReg = false;
			emit server_message("加入“查找服务器”列表成功！");
		}else
			emit server_message("加入列表服务器失败 失败原因：列表服务器异常。");
	} else
		emit server_message("加入列表服务器失败 失败原因：列表服务器异常。");
	if(!isOK) {
		tryTimes--;
		if(tryTimes>0) {
			emit server_message(QString("重新尝试 剩余次数 %1 次").arg(tryTimes));
			QTimer::singleShot(1000,this,SLOT(sendListServerRequest()));
			return;
		} else
			serverListFirstReg = true;
	}
	int time = 3540000;
	if(isOfficialServer) time = 600000;
	QTimer::singleShot(time,Qt::VeryCoarseTimer,this,SLOT(addToListServer()));
	networkReply->deleteLater();
	networkReply = nullptr;
}
