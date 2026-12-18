#pragma once
#include <mdns.h>
#include <string>
struct Discovery {
    static constexpr char service[] = "_oscjson._tcp.local.";
    int listener = -1, browser = -1;
    std::string name, host, remote;
    int port;
    char buffer[2048];
    Discovery(int p, const std::string& id) : port(p) {
        name = "SignalCultLink-" + id + "." + service;
        host = "scl-" + id + ".local.";
        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_port = htons(5353);
        listener = mdns_socket_open_ipv4(&bindAddr);
        browser = mdns_socket_open_ipv4(nullptr);
    }
    ~Discovery() {
        if (listener >= 0)
            mdns_socket_close(listener);
        if (browser >= 0)
            mdns_socket_close(browser);
    }
    static int record(int sock, const sockaddr* from, size_t len, mdns_entry_type_t entry, uint16_t id,
                      uint16_t type, uint16_t, uint32_t ttl, const void* data, size_t size, size_t off,
                      size_t, size_t pos, size_t length, void* context) {
        auto& self = *static_cast<Discovery*>(context);
        char tmp[256];
        auto s = mdns_string_extract(data, size, &off, tmp, sizeof(tmp));
        std::string key(s.str, s.length);
        if (entry == MDNS_ENTRYTYPE_QUESTION && type == MDNS_RECORDTYPE_PTR && key == service) {
            mdns_record_t ptr{}, srv{};
            ptr.name = {service, sizeof(service) - 1};
            ptr.type = MDNS_RECORDTYPE_PTR;
            ptr.data.ptr.name = {self.name.data(), self.name.size()};
            srv.name = ptr.data.ptr.name;
            srv.type = MDNS_RECORDTYPE_SRV;
            srv.data.srv.port = self.port;
            srv.data.srv.name = {self.host.data(), self.host.size()};
            char reply[2048];
            mdns_query_answer_unicast(sock, from, len, reply, sizeof(reply), id, MDNS_RECORDTYPE_PTR, service,
                                      sizeof(service) - 1, ptr, nullptr, 0, &srv, 1);
        }
        if (sock == self.browser && type == MDNS_RECORDTYPE_SRV && ttl && key != self.name &&
            key.starts_with("SignalCultLink-") && key.ends_with(service) && from->sa_family == AF_INET) {
            auto srv = mdns_record_parse_srv(data, size, pos, length, tmp, sizeof(tmp));
            char ip[INET_ADDRSTRLEN];
            if (srv.port && inet_ntop(AF_INET, &((const sockaddr_in*)from)->sin_addr, ip, sizeof(ip)))
                self.remote = std::string(ip) + ":" + std::to_string(srv.port);
        }
        return 0;
    }
    void poll(bool search) {
        if (browser >= 0 && search)
            mdns_query_send(browser, MDNS_RECORDTYPE_PTR, service, sizeof(service) - 1, buffer,
                            sizeof(buffer), 1);
        if (listener >= 0)
            mdns_socket_listen(listener, buffer, sizeof(buffer), record, this);
        if (browser >= 0)
            mdns_query_recv(browser, buffer, sizeof(buffer), record, this, 1);
    }
};
