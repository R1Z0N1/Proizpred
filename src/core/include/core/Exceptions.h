#pragma once
#include <stdexcept>

namespace pe
{
    class EnterpriseError: public std::runtime_error
    {
        public:
            using std::runtime_error::runtime_error;
    };

    class NotFoundError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };

    class NotEnoughMaterialError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };

    class EquipmentUnavailableError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };

    class InvalidOrderStateError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };

    class StorageError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };

    class InvalidArgumentError: public EnterpriseError
    {
        public:
            using EnterpriseError::EnterpriseError;
    };
}