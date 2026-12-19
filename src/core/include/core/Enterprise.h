#pragma once
#include <string>
#include "core/Types.h"

namespace pe
{
    class Enterprise{
        public:
            Enterprise()=default;

            OrderId createOrder(ProductId product,Quantity quantity,Priority priority);

            void planOrder(OrderId order);

            void advance(SimTime until);

            void reportEquipmentFailure(EquipmentId equipment);

            void changePriority(OrderId order,Priority priority);

            void postponeOrder(OrderId order,SimTime newstart);

            SimTime currentTime() const;

            std::string statusReport() const;
        
        private:
            SimTime currentTime_=0;
    };
}